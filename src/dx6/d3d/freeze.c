/* d3d/freeze.c — the scenery frozen: static meshes kept on the render side (fast builds).
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's
 * static state is shared); never compiled alone. */

/* The scenery frozen (fast-inaccuracy builds, the `freeze` option, on by
 * default; « the scenery never changes »). MGameGL's
 * 0x1000d440 names the draws it makes from a model's own pre-lit data
 * (d3d_static_hint, src/hle). Such a draw (its vertices and indices inside
 * the named data, not lit here) drawn three times is frozen: the render thread keeps a copy of its vertices and indices, and
 * its later draws carry no vertices (core 0 copies nothing). The render
 * thread compares each frozen draw's copy with the game's memory before
 * drawing it; a difference marks it (fz_dirty): it moves (an animated crowd),
 * so it is no scenery and the game's thread copies it at every draw from
 * then on. (Not the world matrix: MGameGL gives the device model x view as
 * the world, which changes whenever the camera moves.) Everything is forgotten when a texture is
 * made or released (a stage load). Picture only: the game's state is not
 * touched (rules.md « Graphics that give up authenticity »). */
static struct { uint32_t v0, v1, i0, i1; } shint;

void d3d_static_hint(uint32_t v0, uint32_t v1, uint32_t i0, uint32_t i1)
{
    DCAP(DC_STATIC_HINT, NULL, 0, 4, v0, v1, i0, i1);
    shint.v0 = v0, shint.v1 = v1, shint.i0 = i0, shint.i1 = i1;
}

void d3d_fade_hint(uint32_t verts, uint32_t n);

#ifdef SR2_FAST_INACCURACY
/* The freeze's limits, globals (owner, 2026-11-14: no limit written in the code; their values
 * read once, at the first draw, which allocates the tables): the ids a stage may freeze (at most
 * 65 535: 16-bit ids), the meshes' table, the fades', the lit sources', the stale fades' list, the
 * prefetch's sequence (the table sizes rounded up to a power of two), the draws a lit mesh waits
 * before it is frozen, the frames an unused entry without an id keeps its slot, and the slots a
 * draw looks at in the meshes' table. The meshes' table was 16 384: full ~6 times a frame in SALU's
 * replay (73 817 draws not frozen for want of a slot), 58 339 times over champ10_1; at 65 536 never,
 * and the bytes copied for the render thread fall 54 -> 38 KB a frame in SALU, 78 -> 74 in
 * champ10_1 (traces/fx_t64k_*, same traces and shots; a shorter eviction, 30, changed nothing). Each one
 * reached is counted (fz_over, the [freeze] lines). */
uint32_t sr2_fz_ids = 8192, sr2_fz_tab = 65536, sr2_fz_fade = 4096, sr2_fz_src = 8192, sr2_fd_max = 4096,
         sr2_fz_seq = 4096, sr2_fz_lit_probation = 30, sr2_fz_evict = 120, sr2_fz_probe = 16;
static uint32_t fz_ids_n, fz_tab_n, fz_fade_n, fz_src_n, fd_max_n, fz_seq_n_max;
static struct { uint32_t ids, tab, fade, src, fd, seq; } fz_over;   /* each limit reached */
#define FZ_IDS fz_ids_n
#define FZ_TAB fz_tab_n
#define FZ_FADE fz_fade_n
#define FZ_SRC fz_src_n
#define FD_MAX fd_max_n
#define FZ_SEQ fz_seq_n_max
#define FZ_LIT_PROBATION sr2_fz_lit_probation
static void fz_alloc(void);
typedef struct {
    uint32_t v, vb, i, ib, last;
    uint16_t id, seen;
    uint8_t used, mobile, lit, chk_nofade;      /* chk_nofade: no fade over it at chk's decision; lit: 1 seen lit,
                                                   2 back on the whole probation, 3 frozen early and watched */
    uint32_t cgen;                              /* the fade generation its frozen copy's colours are of */
    uint64_t h;                                 /* a lit mesh on probation: its source's hash at the last draw */
    uint32_t pg;                                /* its pages' generations when it was last taken (fz_pages) */
    uint32_t chk;                               /* the generation (fz_kgen) of its last frozen unlit decision, 0 none */
#ifdef SR2_SCENETAG
    uint32_t st_tags;                           /* the study build: the scene's flows that drew it (bits) */
    uint8_t st_was_frozen, st_unfrozen;
#endif
} fz_ent;
/* the freeze's verdict of each draw: the study build's (d3d/scenetag.c) and the WORK builds' bytes
 * copied by verdict (work.h WK_NF_*, in this order; STW_N: no verdict, the draw not decided) */
enum { STW_OFF, STW_NOSTATIC, STW_BANNED, STW_NOSLOT, STW_MOBILE, STW_FULL, STW_DIRTY, STW_FROZEN,
       STW_LITCHG, STW_PROB, STW_NEW, STW_IDSOVER, STW_N, STW_MOBPG /* WORK builds only: after STW_N */ };
#ifdef SR2_WORK
static int fz_nf_why = STW_N;
#define NF_WHY(w) (fz_nf_why = (w))
#else
#define NF_WHY(w) ((void)0)
#endif
#ifdef SR2_SCENETAG
static int st_why;
static fz_ent *st_e;
#define ST_WHY(w) (st_why = NF_WHY(w))
#define ST_ENT(x) (st_e = (x))
#else
#define ST_WHY(w) NF_WHY(w)
#define ST_ENT(x) ((void)0)
#endif
#ifdef SR2_SCENETAG
static void st_count(const draw_job *j, int why, fz_ent *e, uint32_t vb);
static void st_stage_end(void);
#endif

/* Guest memory given back (pcrecomp PCR-44's hle_memory_freed: a heap block freed, a DLL unloaded, a
 * VirtualFree): each 4 KB page has a generation, raised when memory there is freed; a mesh's entry
 * keeps the sum of its pages' generations, and a different sum makes it a new mesh (2026-11-14: most
 * of the « found changed » frozen meshes were not modified but freed, their memory reused for
 * another mesh, a DLL or a texture: drawn a frame with the old one's copy). The generations only
 * grow, so any free on one of its pages changes the sum. Hashed into 65 536 slots: a collision only
 * makes a mesh new once more. */
static uint32_t fz_pg[1u << 16], fz_pg_all;
static uint32_t fz_pg_new;                      /* meshes made new by a free (the [freeze] line) */
static uint32_t fz_frees;                       /* frees seen (d3d/skip.c: no page to check while unchanged) */
static void *fz_cur_e;                          /* the entry of the draw just decided frozen (fz_mode 2), or NULL */
static void *fz_new_e;                          /* the entry of the draw just frozen (fz_mode 1), or NULL */
/* scene_cache (2026-11-28, d3d/skip.c): a generation raised by every event that may make a kept frozen
 * draw wrong (a mesh's entry made new or mobile, a free on a page holding a frozen mesh, pages made
 * mobile, a writer's notice, a colour generation, a stage load); the render thread's own marks
 * (fz_dirty) count apart. While both stay, a kept draw needs no check. */
static uint32_t fz_gen = 1;
static unsigned long fz_gen_src[8], fz_fade_ticks;
static unsigned long fz_fast;                   /* frozen unlit draws decided by the generation's shortcut */
static int fz_short_on = -1;                   /* fz_short (1): the shortcut below */
static int fz_sc_verify = -1;                   /* fz_short_verify (a study): the shortcut's draws decided whole and compared */
static uint32_t fz_sc_expect;
static unsigned long fz_sc_n, fz_sc_bad;   /* fz_fade_ticks: a faded mesh faded again (not a generation) */             /* what raised it: 0 a free on a mesh page, 1 a fade, 2 an entry made new,
                                                   3 made mobile, 4 a spare with an id, 5 pages made mobile, 6 a stage load,
                                                   7 a lit source banned */
#define FZ_GEN(k) (fz_gen++, fz_gen_src[(k)]++)
static volatile uint32_t fz_dirty_gen;
static uint32_t fz_meshpg[1u << 15];            /* 4 KB pages holding a frozen mesh's vertices or indices */
static inline void fz_meshpg_mark(uint32_t v, uint32_t n)
{
    if (!v || !n || n > (16u << 20))
        return;
    for (uint32_t p = v >> 12, e = (uint32_t)(((uint64_t)v + n - 1) >> 12); p <= e; p++)
        fz_meshpg[p >> 5] |= 1u << (p & 31);
}
static inline uint32_t fz_pg_slot(uint32_t page) { return (page * 2654435761u) >> 16; }
void hle_memory_freed(uint32_t va, uint32_t bytes)
{
    DCAP(DC_MEM_FREED, NULL, 0, 2, va, bytes);
    if (!bytes)
        return;
    fz_frees++;
    const uint32_t p0 = va >> 12, p1 = (uint32_t)(((uint64_t)va + bytes - 1) >> 12);
    if (p1 - p0 >= (1u << 16)) {
        fz_pg_all++;
        FZ_GEN(0);
        return;
    }
    int mesh = 0;
    for (uint32_t p = p0; p <= p1; p++) {
        fz_pg[fz_pg_slot(p)]++;
        mesh |= (int)(fz_meshpg[p >> 5] >> (p & 31) & 1);
    }
    if (mesh)
        FZ_GEN(0);
}
/* the pages the game rewrites every step (d3d_vertices_mobile): one bit per 4 KB page of the
 * 32-bit guest space (128 KB); a mesh touching one is never frozen (its neighbours on the same
 * page with it: copied as before). Cleared at a stage load. */
static uint32_t fz_mobile[1u << 15];
static uint32_t fz_mobile_n;                    /* bits set since the stage's load */
static inline int fz_is_mobile(uint32_t v, uint32_t n)
{
    if (!fz_mobile_n || !n)
        return 0;
    for (uint32_t p = v >> 12, e = (uint32_t)(((uint64_t)v + n - 1) >> 12); p <= e; p++)
        if (fz_mobile[p >> 5] >> (p & 31) & 1)
            return 1;
    return 0;
}
static inline uint32_t fz_pages(uint32_t lo, uint32_t n)
{
    uint32_t sum = fz_pg_all;
    if (!n)
        return sum;
    for (uint32_t p = lo >> 12, e = (lo + n - 1) >> 12; p <= e; p++)
        sum += fz_pg[fz_pg_slot(p)];
    return sum;
}

/* The fades (exe 0x4810b0 recolours ~6 000
 * vertices a frame on the championship's first course; each such mesh was
 * found changed and never frozen again: the frozen draws fell from 170 to
 * 45-65 a frame and the bytes copied for the render thread tripled, lasting
 * after the fades). 0x4810b0's routine names each mesh it recolours
 * (d3d_fade_hint); such a mesh stays frozen: its draws after a fade carry
 * its colours (8 bytes a vertex, fz_mode 4) into the frozen copy, and the
 * render thread's comparison leaves its colours out. The game's thread only;
 * forgotten at a stage load. */
static struct fz_fade_t { uint32_t v, n, gen; } *fz_fade;

static uint32_t *fade_gen(uint32_t v, uint32_t vb, int add, uint32_t n)
{
    fz_alloc();
    uint32_t k = (v * 2654435761u >> 11) & (FZ_FADE - 1);
    for (uint32_t p = 0; p < 32; p++, k = (k + 1) & (FZ_FADE - 1)) {
        if (fz_fade[k].v == v) {
            if (add)
            {
                if (n != fz_fade[k].n)          /* another size: what it covers changes (a shortcut's verdict) */
                    FZ_GEN(1);
                fz_fade[k].n = n, fz_fade[k].gen++, fz_fade_ticks++;   /* only this mesh's draws: checked at the send */
            }
            return vb <= fz_fade[k].n * 32u ? &fz_fade[k].gen : NULL;
        }
        if (!fz_fade[k].v) {
            if (!add)
                return NULL;
            fz_fade[k].v = v, fz_fade[k].n = n, fz_fade[k].gen = 1, FZ_GEN(1);
            return &fz_fade[k].gen;
        }
    }
    if (add)
        fz_over.fade++;
    return NULL;                                /* crowded: such a mesh is found changed, as before */
}

/* The fades made where the frozen copies are (owner, 2026-11-09: « everything graphic on core 1,
 * less to send »). exe 0x4810b0's routine hands a fade over (d3d_fade_defer) instead of writing
 * the mesh's colours: the guest's colours of that mesh are then stale, and the true ones are
 * mesh_color_fade(from, to, t) (src/game/color.c). A frozen mesh's draw sends those parameters
 * (fz_mode 5, a header alone) and the render thread makes the colours in its copy; any reader on
 * the game's thread makes them first in guest memory (d3d_fade_flush: a draw not frozen, a
 * mesh newly frozen, MGameGL's lit path and its lifted draw paths, a stage load). The same
 * colours, the same arithmetic, made elsewhere: the picture is the same (study/
 * vita-optimisation.md « Why champ10_1's first race is heavier »). `fade_defer=0` turns it off.
 * The two colour sets are read by the render thread from guest memory: the game does not
 * rewrite them during a stage (measured: fd_stat.sets_changed). */
#define GUEST_PTR(a) ((void *)hle_ptr(a))   /* what src/game/game.h's GUEST() reads through */
#include "../../game/color.c"

typedef struct { uint32_t v, from, to, n; float t; } fd_ent;
static fd_ent *fd_list;                  /* the game's thread: meshes whose guest colours are stale */
static uint32_t fd_n;
static struct { uint32_t deferred, flushed, sent, scans, why[8]; } fd_stat;
static int fd_why;                              /* the reason of the flush under way (d3d_fade_flush_why) */

/* The list is kept sorted by the first vertex's address (a frozen mesh's fade made on core 1 stays
 * stale in guest memory for good, so the list holds thousands; scanned at each draw it cost core 0
 * up to 10 ms a frame, the console's run13): an exact lookup is a binary search, and a range query
 * looks only at the entries starting less than FD_SPAN before the range (a mesh is at most 65 536
 * vertices of 32 bytes: 2 MB; the walk back stops at the first entry ending before the range when
 * the entries do not overlap, which fades of distinct meshes do not). Insertions and removals move
 * the tail (rare: a mesh's first fade, a flush). */
static uint32_t fd_lower(uint32_t v)            /* the first index whose v >= the given one */
{
    uint32_t lo = 0, hi = fd_n;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (fd_list[mid].v < v)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static int fade_gpu_on(void)                    /* d3d.c draw_exec: the fades made by the GPU */
{
    static int on = -1;
    if (on < 0) {
        on = hal_option("fade_gpu", 1) != 0;
        if (on)
            fprintf(stderr, "[freeze] fade_gpu=1: the frozen meshes' colour fades blended by the GPU\n");
    }
    return on;
}

static int fade_lit_step_on(void)              /* d3d.c draw_exec: a lit faded copy coloured again by steps */
{
    static int on = -1;
    if (on < 0) {
        on = hal_option("fade_lit_step", 1) != 0;
        if (on)
            fprintf(stderr, "[freeze] fade_lit_step=1: a lit faded mesh's copy faded again when t moved by 1/16\n");
    }
    return on;
}

static int fade_defer_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("fade_defer", 1) != 0;
    return on;
}

static fd_ent *fd_find(uint32_t v)
{
    const uint32_t i = fd_lower(v);
    return i < fd_n && fd_list[i].v == v ? &fd_list[i] : NULL;
}

/* the stale mesh holding [v, v + bytes) whole, or NULL: the entry starting at or before v */
static fd_ent *fd_cover(uint32_t v, uint32_t bytes)
{
    uint32_t i = fd_lower(v);
    if (i < fd_n && fd_list[i].v == v)
        return v + bytes <= v + fd_list[i].n * 32u ? &fd_list[i] : NULL;
    while (i-- > 0) {                           /* entries starting before v, nearest first */
        const fd_ent *e = &fd_list[i];
        if (e->v + e->n * 32u <= v)
            return NULL;                        /* ends before v: no earlier one reaches it (no overlap) */
        if (v + bytes <= e->v + e->n * 32u && !((v - e->v) & 31))
            return &fd_list[i];
        fd_stat.scans++;
    }
    return NULL;
}

static void fd_remove(uint32_t i)
{
    memmove(&fd_list[i], &fd_list[i + 1], (fd_n - i - 1) * sizeof fd_list[0]);
    fd_n--;
}

/* the colours made in guest memory now, the mesh no longer stale */
static void fd_apply(uint32_t i)
{
    const fd_ent *e = &fd_list[i];
    mesh_color_fade(GUEST_W(mesh_vertex, e->v), GUEST(mesh_vertex, e->from), GUEST(mesh_vertex, e->to), e->n, e->t);
    fd_stat.flushed++;
    fd_stat.why[fd_why & 7]++;
    fd_remove(i);
}

/* every stale mesh whose vertices meet [lo, hi) made now (the game's thread); why: who reads
 * (counted: 0 a draw not frozen, 1 a draw newly frozen, 2 another draw, 3 MGameGL's lit path,
 * 4 its lifted draw paths, 5 the fade's flagged path, 6 a stage load) */
void d3d_fade_flush(uint32_t lo, uint32_t hi);
void d3d_fade_flush_why(uint32_t lo, uint32_t hi, int why)
{
    DCAP(DC_FADE_FLUSH_WHY, NULL, 0, 3, lo, hi, (uint32_t)why);
    fd_why = why;
    d3d_fade_flush(lo, hi);
}

void d3d_fade_flush(uint32_t lo, uint32_t hi)
{
    DCAP(DC_FADE_FLUSH, NULL, 0, 2, lo, hi);
    if (!fd_n || hi <= lo)
        return;
    if (lo == 0 && hi == 0xFFFFFFFFu) {         /* all of them, from the end (nothing to move) */
        while (fd_n)
            fd_apply(fd_n - 1);
        return;
    }
    uint32_t i = fd_lower(lo);
    while (i > 0 && fd_list[i - 1].v + fd_list[i - 1].n * 32u > lo)   /* one starting before lo, reaching into it */
        i--;
    while (i < fd_n && fd_list[i].v < hi) {
        if (fd_list[i].v + fd_list[i].n * 32u > lo)
            fd_apply(i);                        /* the next entry moved into i */
        else
            i++;
    }
}

/* A probation's hash, four 32-bit lanes in NEON (2026-11-14: the 64-bit multiplies of the
 * former hash cost several instructions each on the PS Vita's 32-bit core; src/hle/neon_emu.h
 * runs the same lanes on the PC). It only tells whether a mesh's bytes changed between two
 * draws: each lane mixes its 4 bytes of every 16 by a multiply and a shift, the lanes folded
 * at the end. mask: the 16-byte half's lanes kept (the colours left out: bytes 16-23 of each
 * 32-byte vertex, the second half's first two lanes) */
static inline uint32x4_t fzh_step(uint32x4_t h, uint32x4_t w)
{
    h = vmulq_u32(veorq_u32(h, w), vdupq_n_u32(0x01000193u));
    return veorq_u32(h, vshrq_n_u32(h, 15));
}
static uint64_t fzh_fold(uint32x4_t h, const uint8_t *p, size_t o, size_t n)
{
    uint64_t r = ((uint64_t)(vgetq_lane_u32(h, 0) ^ vgetq_lane_u32(h, 2)) << 32) | (vgetq_lane_u32(h, 1) ^ vgetq_lane_u32(h, 3) * 0x9E3779B1u);
    for (; o < n; o++)
        r = (r ^ p[o]) * 0x100000001b3ull;
    return r;
}
static inline uint32x4_t fzh_seed(size_t n)
{
    static const uint32_t S[4] = { 0x811C9DC5u, 0x9E3779B9u, 0x85EBCA6Bu, 0xC2B2AE35u };
    return veorq_u32(vld1q_u32(S), vdupq_n_u32((uint32_t)n));
}
static inline uint32x4_t fzh_load(const uint8_t *p)
{
    uint32_t w[4];
    memcpy(w, p, 16);                           /* the guest's bytes need not be aligned */
    return vld1q_u32(w);
}

/* the hash of a probation without the colours (bytes 16-23 of each 32-byte vertex) */
static uint64_t fz_hash_nocol(const uint8_t *p, size_t n)
{
    static const uint32_t K[4] = { 0, 0, 0xFFFFFFFFu, 0xFFFFFFFFu };
    const uint32x4_t keep = vld1q_u32(K);
    uint32x4_t h = fzh_seed(n);
    size_t o = 0;
    for (; o + 32 <= n; o += 32) {
        h = fzh_step(h, fzh_load(p + o));
        h = fzh_step(h, vandq_u32(fzh_load(p + o + 16), keep));
    }
    return fzh_fold(h, p, n, n);                /* a partial vertex was never hashed: as before */
}

/* the same bytes but the colours? (the render thread's comparison of a faded mesh) */
/* fz_equal, fz_xor16, fz_any: d3d.c, beside the NEON include (light_still uses them too) */
/* the 32-byte vertices the same but their colours (bytes 16-23 of each) */
static int same_nocol(const uint8_t *a, const uint8_t *b, size_t n)
{
    static const uint32_t K[4] = { 0, 0, 0xFFFFFFFFu, 0xFFFFFFFFu };   /* bytes 24-31 of the second half */
    const uint32x4_t keep = vld1q_u32(K);
    const int pf = fz_pf();
    size_t o = 0;
    for (; o + 256 <= n; o += 256) {             /* eight vertices, one test (fz_equal's comment) */
        fz_prefetch(a + o, b + o, pf);
        uint32x4_t d = vorrq_u32(fz_xor16(a + o, b + o), vandq_u32(fz_xor16(a + o + 16, b + o + 16), keep));
        for (int k = 32; k < 256; k += 32)
            d = vorrq_u32(d, vorrq_u32(fz_xor16(a + o + k, b + o + k), vandq_u32(fz_xor16(a + o + k + 16, b + o + k + 16), keep)));
        if (fz_any(d))
            return 0;
    }
    for (; o + 64 <= n; o += 64) {
        const uint32x4_t d = vorrq_u32(vorrq_u32(fz_xor16(a + o, b + o), vandq_u32(fz_xor16(a + o + 16, b + o + 16), keep)),
                                       vorrq_u32(fz_xor16(a + o + 32, b + o + 32),
                                                 vandq_u32(fz_xor16(a + o + 48, b + o + 48), keep)));
        if (fz_any(d))
            return 0;
    }
    for (; o + 32 <= n; o += 32)
        if (fz_any(vorrq_u32(fz_xor16(a + o, b + o), vandq_u32(fz_xor16(a + o + 16, b + o + 16), keep))))
            return 0;
    return 1;
}

/* a lit mesh is frozen only after FZ_LIT_PROBATION draws whose source bytes
 * hashed the same each time (lit meshes frozen after 3 draws,
 * arcade at 1280x720: 369 found changed later, each drawn one frame with its
 * former vertices, 3 568 pixels of one shot differing); one that changes on
 * probation is never frozen. Costs a hash of its bytes per draw, on probation only. */
static uint64_t fz_hash(const uint8_t *p, size_t n)
{
    uint32x4_t h = fzh_seed(n);
    size_t o = 0;
    for (; o + 16 <= n; o += 16)
        h = fzh_step(h, fzh_load(p + o));
    return fzh_fold(h, p, o, n);
}
static fz_ent *fz_tab;                          /* the game's thread */
static uint32_t fz_frame, fz_next = 1, fz_epoch = 1;
/* written by the render thread, read by the game's: the epoch (fz_reset's
 * count) of the mark, bit 15 when it is « no room », bit 14 when only the
 * colours differed (a faded mesh: its colours sent again); a mark of another epoch
 * is stale (the render thread is a frame late: it may mark an id of the stage
 * before after the game's thread gave the number to another mesh) */
static volatile uint16_t *fz_dirty;
typedef struct {                                /* the render thread */
    uint8_t *raw;
    uint32_t vb, ib, v, i;
    /* its vertices once converted for the platform (2026-11-12, the owner's plan 2a: run24's
     * `xform` converted every frozen draw again at each frame): kept while the copy is unchanged */
    hal_vertex *cv;
    uint32_t ckey, cbytes;
    uint32_t ccap;                              /* cv's allocation in bytes (kept when its colours go stale) */
    uint32_t cver;                              /* cv's version, for the platform's GPU copy (hal_gfx_draw_static) */
    uint8_t cuv;                                /* uv_inside's verdict on the copy */
    /* `fade_gpu` (2026-11-29, TODO « the colour fades on the GPU »): the copy faded by the GPU, its
     * colours left as they were; the conversion holds the fade's two sets (diffuse A, specular's rgb
     * B) and every draw of the copy carries the last fade's t. Off when the copy is replaced or
     * recoloured (fz_mode 1, 4, a fade made in it) */
    uint8_t gf_on;
    uint32_t gf_from, gf_to;
    float gf_t;
    /* `fade_lit_step` (2026-11-29): a lit copy's fade made again only when t moved by 1/16 (or reached
     * an end): gl_t the t its copy holds (gl_on), its sets gl_from, gl_to */
    uint8_t gl_on;
    uint32_t gl_from, gl_to;
    float gl_t;
#ifdef SR2_FREEZE_AUDIT
    uint32_t kept_frame, kept_epoch;            /* the audit: when the copy was taken */
#endif
} fz_store_t;
static fz_store_t *fz_store;
static size_t fz_bytes, fz_conv_bytes;
static struct { uint64_t frozen_b, copied_b, kept_b; uint32_t dirty, full, ids, banned; } fz_stat;

/* The lit meshes' sources (freeze_lit): an address seen with two sizes is a
 * buffer the game refills with several meshes (on the console: dozens
 * at one address in one frame), never frozen from then on; a model's own data
 * has one size per address. Forgotten at a stage load. */
static struct fz_src_t { uint32_t a, vb; uint8_t used, banned; } *fz_src;

/* `fz_src_sizes` (1; 2026-12-04, performance-facts §4z21 « piste 3 »): a lit source is keyed by its address
 * and its size, so one drawn at two lengths (the same model's vertices lit in two calls of different
 * lengths) is two entries instead of banned. champ10_1's courses 1 and 3: 22 of 24 bans were that, ~40 KB a
 * frame of core 0's copies; none changed in probation (arcade_v2's town, 2026-11-15, gained nothing: its
 * were refilled buffers, which probation and the refill check still catch). 0: keyed by address alone */
static int fz_src_sizes = -1;

static int fz_src_banned(uint32_t a, uint32_t vb)
{
    if (fz_src_sizes < 0)
        fz_src_sizes = hal_option("fz_src_sizes", 1) != 0;
    uint32_t k = (a * 2654435761u >> 13) & (FZ_SRC - 1);
    for (uint32_t p = 0; p < 32; p++, k = (k + 1) & (FZ_SRC - 1)) {
        if (!fz_src[k].used) {
            fz_src[k].used = 1, fz_src[k].a = a, fz_src[k].vb = vb;
            return 0;
        }
        if (fz_src[k].a == a && fz_src_sizes && fz_src[k].vb != vb)
            continue;                           /* fz_src_sizes: another size, another entry */
        if (fz_src[k].a == a) {
            if (fz_src[k].vb != vb && !fz_src[k].banned) {
                fz_src[k].banned = 1, fz_stat.banned++, FZ_GEN(7);
            }
            return fz_src[k].banned;
        }
    }
    fz_over.src++;
    return 1;                                   /* the table crowded: not frozen */
}

/* a lit source whose output was found not to be its copy (d3d.c, light_still failed: another
 * writer refilled the output array): never frozen from then on, as a refilled buffer. Its draw
 * must not keep its bytes under the source's key (2026-11-14: a kept copy of another mesh, drawn
 * for that key until the check caught it a frame later: arcade step 11543, a 12-vertex mesh) */
static void fz_src_ban(uint32_t a)               /* every entry of the source (fz_src_sizes: each of its sizes) */
{
    uint32_t k = (a * 2654435761u >> 13) & (FZ_SRC - 1);
    int hit = 0;
    for (uint32_t p = 0; p < 32; p++, k = (k + 1) & (FZ_SRC - 1)) {
        if (fz_src[k].used && fz_src[k].a != a)
            continue;
        if (!fz_src[k].used && hit)
            return;
        if (!fz_src[k].banned)
            fz_stat.banned++;
        if (!fz_src[k].used)
            fz_src[k].vb = 0;
        fz_src[k].used = 1, fz_src[k].a = a, fz_src[k].banned = 1, FZ_GEN(7);
        if (!fz_src_sizes)
            return;
        hit = 1;
    }
    if (!hit)
        fz_over.src++;
}

static int freeze_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("freeze", 1) != 0;
    return on;
}

/* the converted vertices of a frozen copy dropped (its copy replaced, a stage load) */
static void fz_conv_drop(uint32_t id)
{
    hal_gfx_static_free((int)id);               /* its GPU copy too (kept by the platform until the stage's end) */
    if (fz_store[id].cv) {
        fz_conv_bytes -= fz_store[id].ccap;
        free(fz_store[id].cv);
        fz_store[id].cv = NULL;
        fz_store[id].ckey = 0;
    }
}

/* A frozen copy recoloured (a fade, fz_mode 4 and 5): its conversion no longer valid, but the
 * allocation kept for the conversion made again after the fade
 * (fz_conv_put reuses it: no free and malloc at each fade's start and end on the render
 * thread). ckey 0 is no layout (a key holds the stride, never 0): fz_conv_get misses. */
static void fz_conv_stale(uint32_t id)
{
    if (fz_store[id].cv)
        fz_store[id].ckey = 0;
}

/* a frozen copy's converted vertices, when they were made with the same layout (key) */
static const hal_vertex *fz_conv_get(uint32_t id, uint32_t key, uint32_t bytes, int *uv_in)
{
    if (!fz_store[id].cv || !key || fz_store[id].ckey != key || fz_store[id].cbytes != bytes)
        return NULL;
    static unsigned long hits;
    ++hits;
    if (!(hits & (hits - 1)))
        fprintf(stderr, "[freeze] %lu frozen draws drawn from their kept conversion (%lu KB kept)\n", hits,
                (unsigned long)(fz_conv_bytes / 1024));     /* no %zu in the Vita's newlib */
    *uv_in = fz_store[id].cuv;
    return fz_store[id].cv;
}

/* keep them (within twice the copies' budget: `freeze_kb`) */
static void fz_conv_put(uint32_t id, uint32_t key, const hal_vertex *v, uint32_t bytes, int uv_in)
{
    static size_t budget;
    if (!budget)
        budget = (size_t)hal_option("freeze_kb", 8192) * 2048;
    WORK_R_T0(t_put);                           /* bench.csv's r_conv_put* (work.h) */
    hal_vertex *c;
    if (fz_store[id].cv && fz_store[id].ccap >= bytes) {   /* its former allocation (a fade's end) */
        c = fz_store[id].cv;
        WORK_R_ADD(WR_CONV_REUSE, 1);
    } else {
        fz_conv_drop(id);
        if (fz_conv_bytes + bytes > budget)
            return;
        if (!(c = (hal_vertex *)malloc(bytes)))
            return;
        fz_store[id].ccap = bytes;
        fz_conv_bytes += bytes;
    }
    memcpy(c, v, bytes);
    fz_store[id].cv = c, fz_store[id].ckey = key, fz_store[id].cbytes = bytes, fz_store[id].cuv = (uint8_t)uv_in;
    static uint32_t ver;                        /* a new version for each new contents: never 0, never reused */
    if (!++ver)
        ver = 1;
    fz_store[id].cver = ver;
    WORK_R_NS(WR_CONV_PUT_NS, t_put);
    WORK_R_ADD(WR_CONV_PUT, 1);
}

static void fz_reset_job(const void *data)       /* the render thread: every copy freed */
{
    (void)data;
    hal_gfx_static_reset();                     /* the GPU copies: after the GPU is done with them */
    for (uint32_t k = 1; k < FZ_IDS; k++) {
        free(fz_store[k].raw);
        fz_store[k].raw = NULL;
        fz_conv_drop(k);
    }
    fz_bytes = 0;
}

#ifdef SR2_FREEZE_AUDIT
/* The audit build (`AUDIT=1`, build_vita.py --freeze-audit; owner, 2026-11-14: the owner plays
 * every course with it): the per-frame check always on, and every change it finds written to the
 * log as an « [audit] » line, with the course, the frame, the mesh and what changed, so that a
 * writer of model vertices not yet told to the freeze (docs/game/hle/exe/writers.md) shows on
 * whichever course it runs. The course: the race block [0x50b108]'s +0x54 and +0x58
 * (docs/game/address-map.md). At most FA_MAX lines. */
#define FA_MAX 20000u
static uint32_t fa_lines, fa_stage_changes;
static void fa_course(uint32_t *a, uint32_t *b)
{
    const uint32_t *rb = (const uint32_t *)hle_ptr(0x50B108u);
    const uint32_t blk = rb ? *rb : 0;
    const uint32_t *f = blk ? (const uint32_t *)hle_ptr(blk + 0x54u) : NULL;
    *a = f ? f[0] : 0xFFFFFFFFu, *b = f ? f[1] : 0xFFFFFFFFu;
}
extern void (*dx6_now)(uint32_t *step, uint32_t *frame);   /* dxrec.c: the scenario's step (PC runs) */
static uint32_t fa_step(void)
{
    uint32_t st = 0, f = 0;
    if (dx6_now)
        dx6_now(&st, &f);
    return st;
}
/* the last notices of d3d_vertices_written (game's thread), read by the check (render thread): a
 * change found over a region noticed in the last frames is the known writer's, seen by the check
 * of a draw made before it wrote (the render thread is a frame late) */
#define FA_NOTES 1024u                          /* a power of two: a frame's fades fit */
static struct { uint32_t lo, hi, frame; } fa_note[FA_NOTES];
static uint32_t fa_note_n;
static void fa_note_add(uint32_t lo, uint32_t bytes)
{
    const uint32_t k = fa_note_n++ & (FA_NOTES - 1);
    fa_note[k].lo = lo, fa_note[k].frame = fz_frame, fa_note[k].hi = lo + bytes;
}
static int fa_noticed(uint32_t lo, uint32_t n)
{
    for (uint32_t k = 0; k < FA_NOTES; k++)
        if (fa_note[k].hi && lo < fa_note[k].hi && lo + n > fa_note[k].lo && fz_frame - fa_note[k].frame <= 4)
            return 1;
    return 0;
}
#define FA_LOG(...) do { if (fa_lines < FA_MAX) { fa_lines++; fprintf(stderr, __VA_ARGS__); } } while (0)
#endif

static int fz_log = -1;                         /* SR2_FZ_LOG */
static void fz_reset(void)                       /* the game's thread: a stage load */
{
    d3d_fade_flush_why(0, 0xFFFFFFFFu, 6);
    {                                           /* SR2_FZ_LOG (a study, 2026-11-25): each reset's frame
                                                   and cause (1 a texture made, 2 a texture released) */
        if (fz_log < 0)
            fz_log = getenv("SR2_FZ_LOG") != NULL;
        if (fz_log)
            fprintf(stderr, "[freeze] reset frame %u why %d copies %u\n", fz_frame, fz_reset_why, fz_next - 1);
    }
    if (fz_next == 1)
        return;
    {   /* A texture swapped within a stage keeps the frozen scenery (2026-11-25, performance-facts §4w:
         * at each race's finish 14 textures released and 3 made, 600-1 900 copies dropped and made
         * again, ~17 ms of the console). Kept when the race block's course words ([0x50b108] + 0x54,
         * + 0x58; the audit's fa_course) are those of the last reset and the frame has had fewer than
         * 32 texture events; a stage load (dozens of textures, another course) or no race block
         * resets as before. Exact for the vertices whatever the texture: a frozen copy is the game's
         * vertices (a page freed since it was taken makes it new: fz_pages), never a texture. */
        static uint32_t last_a = 0xFFFFFFFFu, last_b = 0xFFFFFFFFu, ev_frame, ev_n;
        const uint32_t *rb = (const uint32_t *)hle_ptr(0x50B108u);
        const uint32_t blk = rb ? *rb : 0;
        const uint32_t *f = blk ? (const uint32_t *)hle_ptr(blk + 0x54u) : NULL;
        const uint32_t a = f ? f[0] : 0xFFFFFFFFu, b = f ? f[1] : 0xFFFFFFFFu;
        if (ev_frame != fz_frame)
            ev_frame = fz_frame, ev_n = 0;
        ev_n++;
        static int keep = -1;                   /* option fz_keep_on_swap (1; 0 resets at every texture, as before) */
        if (keep < 0)
            keep = hal_option("fz_keep_on_swap", 1) != 0;
        if (f && a == last_a && b == last_b && ev_n < 32 && keep) {
            if (fz_log)
                fprintf(stderr, "[freeze] kept frame %u (course %u/%u, event %u)\n", fz_frame, a, b, ev_n);
            return;
        }
        last_a = a, last_b = b;
    }
#ifdef SR2_FREEZE_AUDIT
    {
        uint32_t ca, cb;
        fa_course(&ca, &cb);
        FA_LOG("[audit] stage left at frame %u (course %d/%d): %u changes found; %u meshes made new by a free so far\n",
               fz_frame, (int)ca, (int)cb, fa_stage_changes, fz_pg_new);
        fa_stage_changes = 0;
    }
#endif
    /* the render thread's jobs queued so far carried out first: they compare frozen copies
     * with guest memory (and make fades from it) a frame late, and a stage change frees that
     * memory right after (VirtualFree: PROT_NONE on the PC, a crash under perf's slower
     * render thread at arcade's frame 1411, traces/oa7_arcade, 2026-11-11) */
    hal_gfx_sync();
#ifdef SR2_SCENETAG
    st_stage_end();
#endif
    memset(fz_tab, 0, FZ_TAB * sizeof *fz_tab);
    memset(fz_src, 0, FZ_SRC * sizeof *fz_src);
    memset(fz_meshpg, 0, sizeof fz_meshpg);
    FZ_GEN(6);
    memset(fz_fade, 0, FZ_FADE * sizeof *fz_fade);
    if (fz_mobile_n)                            /* a stage's addresses are reused by the next */
        memset(fz_mobile, 0, sizeof fz_mobile), fz_mobile_n = 0;
    fz_next = 1;
    fz_epoch = fz_epoch % 0x3FFFu + 1;
    const uint8_t none = 0;
    hal_gfx_job(fz_reset_job, &none, sizeof none);
}

/* The tables' cache misses (perf on the PC, champ10_1: the first probe of fz_tab, fz_fade and
 * fz_src took ~40 % of d3d_draw's samples): a frame draws its meshes in nearly the order of the
 * frame before, so each draw records where its probes start and asks the cache for the slots of
 * the draw that followed it a frame ago. A prefetch changes no result. */
static struct fz_seq_t { uint32_t tab, fade, src; } *fz_seq[2];
static uint32_t fz_seq_n, fz_seq_frame;

static inline void fz_prefetch_next(uint32_t tab, uint32_t fade, uint32_t src)
{
    const uint32_t cur = fz_frame & 1;
    if (fz_seq_frame != fz_frame)
        fz_seq_frame = fz_frame, fz_seq_n = 0;
    const uint32_t d = fz_seq_n++;
    if (d + 1 >= FZ_SEQ) {
        fz_over.seq += d + 1 == FZ_SEQ;
        return;
    }
    fz_seq[cur][d].tab = tab, fz_seq[cur][d].fade = fade, fz_seq[cur][d].src = src;
    const uint32_t nt = fz_seq[cur ^ 1][d + 1].tab, nf = fz_seq[cur ^ 1][d + 1].fade, ns = fz_seq[cur ^ 1][d + 1].src;
    __builtin_prefetch(&fz_tab[nt & (FZ_TAB - 1)]);
    __builtin_prefetch(&fz_fade[nf & (FZ_FADE - 1)]);
    __builtin_prefetch(&fz_src[ns & (FZ_SRC - 1)]);
}

/* the game's thread: what to do with this draw (fz_mode, fz_id) */
/* `freeze_lit` (hal_option, 1 by default; the slow frames'
 * first lever): the lit meshes frozen too. MGameGL's lighting is deferred to
 * where the draw runs (d3d_defer_light): 0x1000cce0 copies each lit mesh's
 * vertices unlit from the model's own data into its output array, then the
 * draw takes them from there, every frame. Such a draw is keyed by its
 * source in the model (dl.src), whose bytes are what the output array holds,
 * and frozen as the pre-lit ones; the lighting is still done at each draw
 * (by the GPU, or by the CPU on a copy of the frozen vertices), so the
 * picture is the same. */
/* WARNING (the owner's console): the source of a lit mesh is
 * not always the model's own data. In a race, dozens of different meshes (35
 * to 453 vertices) were found changed at one source address (0x03afcba0) in
 * the same frame: a buffer the game refills; a frozen copy was then drawn one
 * frame with vertices no longer its own (models and the crowd flickering,
 * 2 567 « found changed » in one session against 2-4 for the scenery alone).
 * Since then a source address seen with two sizes is banned (fz_src_banned);
 * with it, Linux: arcade at 1280x720 and champ10_1 shots identical to
 * freeze_lit=0, arcade 6 found changed (5 without), traces equal. On again by
 * default. If models flicker again: `freeze_lit=0`, and
 * look at sr2.log's [freeze] « found changed » lines (several sizes at one
 * address means another refilled buffer the ban does not catch). */
static int freeze_lit_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("freeze_lit", 1) != 0;
    return on;
}

static void fz_alloc(void)                       /* the tables, sized by the limits at the first draw */
{
    if (fz_tab)
        return;
    const uint32_t pw[4] = {sr2_fz_tab, sr2_fz_fade, sr2_fz_src, 0};
    uint32_t r[3];
    for (int k = 0; k < 3; k++) {
        r[k] = 64;
        while (r[k] < pw[k] && r[k] < (1u << 26))
            r[k] <<= 1;
    }
    fz_tab_n = r[0], fz_fade_n = r[1], fz_src_n = r[2];
    fz_ids_n = sr2_fz_ids < 2 ? 2 : sr2_fz_ids > 65535 ? 65535 : sr2_fz_ids;
    fd_max_n = sr2_fd_max ? sr2_fd_max : 1;
    fz_seq_n_max = sr2_fz_seq < 2 ? 2 : sr2_fz_seq;
    fz_fade = calloc(fz_fade_n, sizeof *fz_fade), fz_src = calloc(fz_src_n, sizeof *fz_src);
    fd_list = calloc(fd_max_n, sizeof *fd_list), fz_store = calloc(fz_ids_n, sizeof *fz_store);
    fz_dirty = calloc(fz_ids_n, sizeof *fz_dirty);
    fz_seq[0] = calloc(fz_seq_n_max, sizeof *fz_seq[0]), fz_seq[1] = calloc(fz_seq_n_max, sizeof *fz_seq[1]);
    fz_tab = calloc(fz_tab_n, sizeof *fz_tab);
    if (!fz_tab || !fz_fade || !fz_src || !fd_list || !fz_store || !fz_dirty || !fz_seq[0] || !fz_seq[1]) {
        fprintf(stderr, "[freeze] out of memory for the tables\n");
        abort();
    }
    fprintf(stderr, "[freeze] limits: ids %u, meshes %u (probe %u), fades %u, lit sources %u, stale fades %u, prefetch %u, lit probation %u, evict %u\n",
            fz_ids_n, fz_tab_n, sr2_fz_probe, fz_fade_n, fz_src_n, fd_max_n, fz_seq_n_max, sr2_fz_lit_probation, sr2_fz_evict);
}

static uint64_t fz_tz;                           /* fz_decide's laps (the game's thread) */
static void fz_decide_in(draw_job *j, uint32_t verts, uint32_t vb, uint32_t idx, uint32_t ib)
{
    fz_alloc();
    j->fz_mode = j->fz_id = j->fz_fade = 0;
    j->fz_v = verts;
    fz_cur_e = fz_new_e = NULL;
    ST_WHY(STW_OFF), ST_ENT(NULL);
    if (!freeze_on())
        return;
#ifdef SR2_WORK
    fz_tz = sr2_work_lap_on ? sr2_work_ns() : 0;  /* sampled with its draw (d3d_draw's WORK_T0V) */
#endif
    int lit_banned = 0;
    const uint32_t lit_src = j->light ? dl.src + (verts - dl.lo) : 0;
    {
        const uint32_t kv = j->light ? lit_src : verts;
        fz_prefetch_next((kv * 2654435761u ^ idx * 40503u ^ vb) & (FZ_TAB - 1), (kv * 2654435761u >> 11) & (FZ_FADE - 1),
                         (kv * 2654435761u >> 13) & (FZ_SRC - 1));
    }
    WORK_LAP(WK_FZ_PRE_NS, fz_tz);
    if (j->light) {
        if (!freeze_lit_on())
            return;
        verts = lit_src;                        /* the model's vertices the output array's copy came from */
        j->fz_v = verts;
        lit_banned = fz_src_banned(verts, vb);
    } else if (!shint.v1 || verts < shint.v0 || verts + vb > shint.v1 || (ib && (idx < shint.i0 || idx + ib > shint.i1))) {
        ST_WHY(STW_NOSTATIC);
        return;
    }
    WORK_LAP(WK_FZ_LIT_NS, fz_tz);
    fz_ent *e = NULL, *spare = NULL;
    uint32_t k = (verts * 2654435761u ^ idx * 40503u ^ vb) & (FZ_TAB - 1);
    for (uint32_t p = 0; p < sr2_fz_probe; p++, k = (k + 1) & (FZ_TAB - 1)) {
        fz_ent *t = &fz_tab[k];
        if (t->used && t->v == verts && t->vb == vb && t->i == idx && t->ib == ib) {
            e = t;
            break;
        }
        if (!spare && (!t->used || (!t->id && fz_frame - t->last > sr2_fz_evict)))
            spare = t;
    }
    WORK_LAP(WK_FZ_PROBE_NS, fz_tz);
    /* The shortcut (2026-11-28, study/draw-chain-review.md §10 item 1): an unlit mesh frozen, not faded,
     * decided frozen under the same generation (fz_gen, raised by a free on a frozen mesh's page, new
     * mobile pages, an entry made mobile or new, a mesh newly faded, a stage load; the render thread's
     * marks; the epoch): the mobile pages, the pages' generations, the fade's table and the dirty mark
     * would all answer as then, so the same decision without reading them. */
    if (fz_short_on && e && !j->light && e->id && !e->mobile && e->chk_nofade && e->chk == fz_gen + fz_dirty_gen + fz_epoch &&
        fz_sc_verify)
        fz_sc_expect = e->id;                   /* fz_short_verify: the whole decision made, compared in fz_decide */
    else if (fz_short_on && e && !j->light && e->id && !e->mobile && e->chk_nofade && e->chk == fz_gen + fz_dirty_gen + fz_epoch) {
        ST_ENT(e);
        e->last = fz_frame;
        ST_WHY(STW_FROZEN);
        j->fz_mode = 2, j->fz_id = e->id;
        fz_cur_e = e;
        fz_fast++;
        WORK_LAP(WK_FZ_REST_NS, fz_tz);
        return;
    }
    int mob_pg = 0;
    if (fz_is_mobile(verts, vb))
        lit_banned = mob_pg = 1;                /* rewritten every step by the game (d3d_vertices_mobile) */
    const uint32_t pg = fz_pages(verts, vb) + fz_pages(idx, ib) * 3u;
#ifdef SR2_FREEZE_AUDIT
    j->fz_pg = pg;
#endif
    if (e && e->pg != pg) {                     /* its memory freed since: another mesh at the same place */
        if (e->id)
            fz_pg_new++;
        memset(e, 0, sizeof *e);
        e->used = 1, e->v = verts, e->vb = vb, e->i = idx, e->ib = ib, e->pg = pg;
        FZ_GEN(2);
    }
    ST_ENT(e);
    if (lit_banned) {                           /* a refilled buffer: copied at every draw, its frozen copy dropped */
        ST_WHY(STW_BANNED);
        if (mob_pg)
            NF_WHY(STW_MOBPG);
        if (e) {
            if (e->id || !e->mobile)            /* a change: a refilled buffer is marked again at every draw */
                FZ_GEN(3);
            e->id = 0, e->mobile = 1;
        }
        return;
    }
    if (!e) {
        if (!spare) {
            ST_WHY(STW_NOSLOT);
            fz_over.tab++;
            return;
        }
        if (spare->id)
            FZ_GEN(4);
        memset(spare, 0, sizeof *spare);
        e = spare;
        e->used = 1, e->v = verts, e->vb = vb, e->i = idx, e->ib = ib, e->pg = pg;
    }
    ST_ENT(e);
    e->last = fz_frame;
    if (e->mobile) {
        ST_WHY(STW_MOBILE);
        return;
    }
    const uint32_t *fg = j->stride == 32 ? fade_gen(verts, vb, 0, 0) : NULL;
    j->fz_fade = fg != NULL;
    WORK_LAP(WK_FZ_FADEGEN_NS, fz_tz);
    const uint16_t mark = e->id ? fz_dirty[e->id] : 0;
    int marked = e->id && (mark & 0x3FFFu) == fz_epoch;
    if (marked && fg && (mark & 0x4000u)) {    /* a faded mesh's colours only: sent again, still frozen */
        fz_dirty[e->id] = 0;
        e->cgen = 0;
        marked = 0;
    }
    if (marked && (mark & 0x8000u)) {           /* no room for its copy: copied at every draw, as before */
        ST_WHY(STW_FULL);
        fz_stat.full++;
        e->id = 0, e->mobile = 1, FZ_GEN(3);
        return;
    }
    if (marked) {                               /* its bytes changed: not scenery, copied from now on */
        ST_WHY(STW_DIRTY);
        fz_stat.dirty++;
        e->id = 0, e->mobile = 1, FZ_GEN(3);
        if (fz_stat.dirty <= 32)
            fprintf(stderr, "[freeze] found changed at frame %u: %u vertices at 0x%08x, %u indices\n", fz_frame, vb / 32, verts, ib / 2);
    }
    if (e->mobile) {
        static int hide = -1;                   /* SR2_FZ_HIDE=1 (a diagnostic): such draws not drawn, to see what they are */
        if (hide < 0)
            hide = getenv("SR2_FZ_HIDE") != NULL;
        if (hide)
            j->fz_mode = 3;
        return;
    }
    static int lit_early = -1;                  /* fz_lit_early (2026-12-05): a lit mesh frozen after 3 equal
                                                   draws, its hash still checked before each draw until
                                                   FZ_LIT_PROBATION: the same verdicts, without the copies */
    if (lit_early < 0) {
        lit_early = hal_option("fz_lit_early", 1) != 0;
        fprintf(stderr, "[freeze] lit meshes: %s (fz_lit_early=%d)\n",
                lit_early ? "frozen after 3 equal draws, watched until their probation's end" : "copied through their probation", lit_early);
    }
    if (e->id && e->lit == 3 && j->light) {    /* frozen early as lit, still watched */
        const uint64_t h = fg ? fz_hash_nocol((const uint8_t *)hle_ptr(verts), vb) : fz_hash((const uint8_t *)hle_ptr(verts), vb);
        WORK_ADD(WK_CMP_BYTES, vb);
        if (h != e->h) {                        /* changed before this draw: copied from now on, as on probation */
            ST_WHY(STW_LITCHG);
            e->id = 0, e->mobile = 1, e->lit = 1, FZ_GEN(3);
            return;
        }
        if (++e->seen >= FZ_LIT_PROBATION)
            e->lit = 1;                         /* its probation's end: frozen as the others */
    }
    if (e->id) {
        ST_WHY(STW_FROZEN);
        j->fz_mode = 2, j->fz_id = e->id;
        fz_cur_e = e;
        if (fg && e->cgen != *fg)
            j->fz_mode = 4, e->cgen = *fg;
        e->chk = j->light ? 0 : fz_gen + fz_dirty_gen + fz_epoch, e->chk_nofade = fg == NULL;
        WORK_LAP(WK_FZ_REST_NS, fz_tz);
        return;
    }
    if (j->light) {                             /* a lit mesh: on probation first */
        const uint64_t h = fg ? fz_hash_nocol((const uint8_t *)hle_ptr(verts), vb) : fz_hash((const uint8_t *)hle_ptr(verts), vb);
        WORK_ADD(WK_CMP_BYTES, vb);
        if (e->seen && h != e->h) {
            ST_WHY(STW_LITCHG);
            e->mobile = 1, FZ_GEN(3);
            return;
        }
        e->h = h;
        if (!e->lit)
            e->lit = 1;
    }
    const uint32_t thr = j->light && (!lit_early || e->lit == 2) ? FZ_LIT_PROBATION : 3;
    ST_WHY(STW_PROB);
    ++e->seen;
    if (e->seen == thr && fz_next >= FZ_IDS)
        fz_over.ids++, ST_WHY(STW_IDSOVER);     /* a mesh ready to freeze, no id left */
    if (e->seen >= thr && fz_next < FZ_IDS && ad_fz_max && ad_fz_new >= ad_fz_max) {
        WORK_ADD(WK_FZ_HELD, 1);                /* fz_new_max: this frame's quota used, a later frame's (detail.c) */
        return;
    }
    if (e->seen >= thr && fz_next < FZ_IDS) {
        ad_fz_new++;
        e->id = (uint16_t)fz_next++;
        e->cgen = fg ? *fg : 0;
        fz_meshpg_mark(verts, vb), fz_meshpg_mark(idx, ib);
        j->fz_mode = 1, j->fz_id = e->id;
        fz_new_e = e;
        if (j->light && thr < FZ_LIT_PROBATION)
            e->lit = 3;                         /* frozen early: watched (fz_lit_early) */
        ST_WHY(STW_NEW);
        fz_stat.ids++;
        WORK_ADD(WK_FZ_NEW, 1);
    }
}

/* fz_lit_early: a lit mesh frozen at its 3rd draw whose output was found not to be its source's copy
 * (d3d.c, light_still): its entry put back on the whole probation (FZ_LIT_PROBATION draws, e->lit 2)
 * instead of its source banned. The draws of a shared output array (one array, several models lit into
 * it in turn) fail there at an early draw where the 30-draw probation froze them later, when they
 * matched (champ10_1 course 1, 2026-12-05). 1: done, the draw's copy not kept; 0: ban as before */
static int fz_lit_retry(const draw_job *j)
{
    fz_ent *e = (fz_ent *)fz_new_e;
    if (!e || j->fz_mode != 1 || e->id != j->fz_id || e->lit != 3)
        return 0;
    e->id = 0, e->seen = 0, e->lit = 2, FZ_GEN(3);
    return 1;
}

#ifdef SR2_SCENETAG
#include "scenetag.c"
#endif

/* fz_decide_in, its laps' clock kept here so that the time after its last lap (the paths that end
 * with none: a lit mesh's probation hash, a mobile or banned draw, a new id) is counted too */
static void fz_decide(draw_job *j, uint32_t verts, uint32_t vb, uint32_t idx, uint32_t ib)
{
    fz_tz = 0;
    if (fz_sc_verify < 0)
        fz_sc_verify = hal_option("fz_short_verify", 0) != 0;
    fz_sc_expect = 0;
    if (fz_short_on < 0)
        fz_short_on = hal_option("fz_short", 1) != 0;   /* the generation's shortcut (0: every check made) */
    fz_decide_in(j, verts, vb, idx, ib);
    if (fz_sc_expect) {
        const int same = j->fz_mode == 2 && j->fz_id == fz_sc_expect && !j->fz_fade;
        fz_sc_n++, fz_sc_bad += !same;
        if (!same && fz_sc_bad <= 16)
            fprintf(stderr, "[freeze] shortcut verify: id %u decided mode %u id %u fade %u\n", fz_sc_expect, j->fz_mode, j->fz_id, j->fz_fade);
        if (!(fz_sc_n & (fz_sc_n - 1)))
            fprintf(stderr, "[freeze] shortcut verify: %lu draws, %lu differ\n", fz_sc_n, fz_sc_bad);
    }
#ifdef SR2_SCENETAG
    st_count(j, st_why, st_e, vb);
#endif
    WORK_LAP(WK_FZ_HASH_NS, fz_tz);
}

/* the render thread: a draw's vertices and indices, from its job or its copy;
 * NULL when the frozen copy is missing (dropped: drawn by its next copy) */
static const uint8_t *fz_raw(const draw_job *j, const uint8_t *raw, uint32_t mode)
{
    static int budget = -1;
    if (budget < 0)
        budget = hal_option("freeze_kb", 8192);
    const size_t vb = (size_t)j->nv * j->stride, ib = (size_t)j->ni * 2;
    if (mode == 1) {                            /* keep a copy (within the budget) */
        fz_store[j->fz_id].gf_on = fz_store[j->fz_id].gl_on = 0;
        WORK_R_T0(t_keep);                      /* bench.csv's r_fz_keep* (work.h) */
        WORK_R_ADD(WR_FZ_KEEP, 1);
        uint8_t *c = fz_bytes + vb + ib <= (size_t)budget * 1024 ? (uint8_t *)malloc(vb + ib) : NULL;
        if (!c) {
            fz_dirty[j->fz_id] = (uint16_t)(j->fz_epoch | 0x8000u), fz_dirty_gen++;   /* no room: the game's thread copies it as before */
            return raw;
        }
        memcpy(c, raw, vb + ib);
        fz_conv_drop(j->fz_id);
        if (fz_store[j->fz_id].raw)
            fz_bytes -= fz_store[j->fz_id].vb + fz_store[j->fz_id].ib, free(fz_store[j->fz_id].raw);
        fz_store[j->fz_id].raw = c, fz_store[j->fz_id].vb = (uint32_t)vb, fz_store[j->fz_id].ib = (uint32_t)ib;
        fz_store[j->fz_id].v = j->fz_v, fz_store[j->fz_id].i = j->fz_i;
#ifdef SR2_FREEZE_AUDIT
        fz_store[j->fz_id].kept_frame = fz_frame, fz_store[j->fz_id].kept_epoch = j->fz_epoch;
        if (memcmp(c, hle_ptr(j->fz_v), vb) || (ib && memcmp(c + vb, hle_ptr(j->fz_i), ib)))
            FA_LOG("[audit] id %u kept at frame %u: the draw's bytes are not the guest's at 0x%08x (%u vertices, light %u, mode %u)\n",
                   j->fz_id, fz_frame, j->fz_v, (uint32_t)j->nv, (uint32_t)(j->light != 0), (uint32_t)j->fz_mode);
        if (memcmp(c, hle_ptr(j->fz_v), vb)) {
            const uint32_t *x = (const uint32_t *)(const void *)c, *g = (const uint32_t *)hle_ptr(j->fz_v);
            FA_LOG("[audit]   at the decision: light %u, in the lit output %u, verts 0x%08x read from 0x%08x, fade %u\n", j->fz_dbg & 1, (j->fz_dbg >> 1) & 1,
                   j->fz_verts, j->fz_vfrom, (uint32_t)j->fd_apply);
            FA_LOG("[audit]   drawn %08x %08x %08x %08x %08x %08x %08x %08x\n", x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7]);
            FA_LOG("[audit]   guest %08x %08x %08x %08x %08x %08x %08x %08x (pages %u at the draw, %u now)\n", g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7],
                   j->fz_pg, fz_pages(j->fz_v, vb) + fz_pages(j->fz_i, ib) * 3u);
        }
#endif
        fz_bytes += vb + ib;
        WORK_R_NS(WR_FZ_KEEP_NS, t_keep);
        return raw;
    }
    uint8_t *c = fz_store[j->fz_id].raw;
    if (!c || fz_store[j->fz_id].vb != vb || fz_store[j->fz_id].ib != ib)
        return NULL;
    if (mode == 4 || mode == 5) {               /* the copy's colours rewritten: its conversion stale */
        fz_conv_stale(j->fz_id);
        fz_store[j->fz_id].gf_on = fz_store[j->fz_id].gl_on = 0;   /* (a lit step: set again by draw_exec) */
        WORK_R_ADD(WR_FADE_COPY, 1);
    }
#ifdef SR2_WORK
    static uint32_t chk_n;                      /* the check below timed on one draw in eight */
    const uint64_t t_chk = !(++chk_n & 7) ? sr2_work_ns() : 0;
#endif
    if (mode == 4)                              /* a faded mesh's new colours into its copy */
        for (uint32_t k = 0; k < j->nv; k++)
            memcpy(c + (size_t)k * 32 + 16, raw + (size_t)k * 8, 8);
    else if (mode == 5)                         /* a fade handed over: its colours made here, in the copy */
        mesh_color_fade((mesh_vertex *)(void *)c, GUEST(mesh_vertex, j->fd_from), GUEST(mesh_vertex, j->fd_to), j->nv, j->fd_t);
    /* still the game's bytes? (read while the game's thread may write them:
     * a difference seen by mistake only makes it copied again); a faded
     * mesh's colours left out (the game may have faded it again since) */
    /* Off by default (owner, 2026-11-15: no per-frame check, no slow net either): every writer of
     * model vertices the game has tells the freeze (docs/game/hle/exe/writers.md and its
     * Champagn, MGameGL pages; PCR-44 for freed memory), checked by the audit build over the
     * scenarios (0 changes) and by the shots with the check off (identical over six scenarios).
     * A writer missed shows as a mesh kept in its old shape until the stage's end: picture only,
     * fast builds only. `fz_check=1` turns the check back on (to look into such a mesh); the
     * audit build (AUDIT=1) always checks and logs. Its cost: run55, core 1 -0.9 to -2.0 ms a
     * frame, core 0 -0.17 to -0.45 (performance-facts.md §4b). */
    static int check = -1;
    if (check < 0) {
#ifdef SR2_FREEZE_AUDIT
        check = 1;                              /* the audit build: always checked */
#else
        check = hal_option("fz_check", 0) != 0;
#endif
        if (check)
            fprintf(stderr, "[freeze] fz_check=1: the frozen copies checked at every draw\n");
    }
    if (!check)
        return c;
    const uint8_t *gv = (const uint8_t *)hle_ptr(j->fz_v), *gi = ib ? (const uint8_t *)hle_ptr(j->fz_i) : NULL;
    const int same_i = !ib || fz_equal(c + vb, gi, ib);
    if (!same_i || (j->fz_fade ? !same_nocol(c, gv, vb) : !fz_equal(c, gv, vb))) {
        if (j->stride == 32 && same_i && same_nocol(c, gv, vb)) {
#ifdef SR2_FREEZE_AUDIT
            if ((fz_dirty[j->fz_id] & 0x3FFFu) != j->fz_epoch || !(fz_dirty[j->fz_id] & 0x4000u)) {
                uint32_t ca, cb;
                fa_course(&ca, &cb);
                char which[96];
                int w = 0;
                for (uint32_t q = 0; q < vb / 32 && w < 80; q++)
                    if (memcmp(c + q * 32 + 16, gv + q * 32 + 16, 8))
                        w += snprintf(which + w, sizeof which - (size_t)w, " %u", q);
                which[w] = 0;
                FA_LOG("[audit] %s at frame %u (step %u), course %d/%d: %u vertices at 0x%08x, colours only (fade %u); vertices%s\n",
                       fa_noticed(j->fz_v, (uint32_t)vb) ? "known colour change (after a notice)" : "colour change", fz_frame, fa_step(),
                       (int)ca, (int)cb, (uint32_t)(vb / 32), j->fz_v, (uint32_t)j->fz_fade, which);
            }
#endif
            fz_dirty[j->fz_id] = (uint16_t)(j->fz_epoch | 0x4000u), fz_dirty_gen++;   /* colours only: a faded mesh gets them again */
            WORK_R_ADD(WR_FZ_CMP_BYTES, vb + ib);
            return c;
        }
#ifdef SR2_FREEZE_AUDIT
        if ((fz_dirty[j->fz_id] & 0x3FFFu) != j->fz_epoch) {
            uint32_t ca, cb, np = 0, nc = 0, nt = 0;
            fa_course(&ca, &cb);
            fa_stage_changes++;
            if (j->stride == 32) {
                for (size_t o = 0; o < vb; o += 32) {
                    np += memcmp(c + o, gv + o, 12) != 0;
                    nc += memcmp(c + o + 16, gv + o + 16, 8) != 0;
                    nt += memcmp(c + o + 24, gv + o + 24, 8) != 0;
                }
            }
            FA_LOG("[audit] id %u: kept at frame %u (epoch %u), this draw's epoch %u, now %u\n", j->fz_id,
                   fz_store[j->fz_id].kept_frame, fz_store[j->fz_id].kept_epoch, j->fz_epoch, fz_epoch);
            if (fz_store[j->fz_id].v != j->fz_v || fz_store[j->fz_id].i != j->fz_i)
                FA_LOG("[audit] id %u: its kept copy is of 0x%08x/0x%08x, the draw's 0x%08x/0x%08x (epoch %u, now %u)\n", j->fz_id,
                       fz_store[j->fz_id].v, fz_store[j->fz_id].i, j->fz_v, j->fz_i, j->fz_epoch, fz_epoch);
            FA_LOG("[audit] %s at frame %u (step %u), course %d/%d: %u bytes of vertices at 0x%08x (stride %u, %u indices at 0x%08x): positions %u, colours %u, texture coordinates %u; indices %s\n",
                   fa_noticed(j->fz_v, (uint32_t)vb) ? "known change (after a notice)"
                   : fz_pages(j->fz_v, vb) + fz_pages(j->fz_i, ib) * 3u != j->fz_pg ? "known change (memory freed since the draw)" : "change", fz_frame, fa_step(), (int)ca, (int)cb, (uint32_t)vb, j->fz_v, (uint32_t)j->stride, (uint32_t)(ib / 2), j->fz_i,
                   np, nc, nt, same_i ? "same" : "changed");
        }
#endif
        if ((fz_dirty[j->fz_id] & 0x3FFFu) != j->fz_epoch && j->stride == 32) {   /* what changed in it: positions, colours, texture coordinates */
            const uint8_t *g = (const uint8_t *)hle_ptr(j->fz_v);
            uint32_t np = 0, nc = 0, nt = 0;
            for (size_t o = 0; o < vb; o += 32) {
                np += memcmp(c + o, g + o, 12) != 0;
                nc += memcmp(c + o + 16, g + o + 16, 8) != 0;
                nt += memcmp(c + o + 24, g + o + 24, 8) != 0;
            }
            fprintf(stderr, "[freeze] %u vertices changed: positions %u, colours %u, texture coordinates %u; indices %s\n",
                    (uint32_t)(vb / 32), np, nc, nt, ib && memcmp(c + vb, hle_ptr(j->fz_i), ib) ? "changed" : "same");
        }
        fz_dirty[j->fz_id] = (uint16_t)j->fz_epoch, fz_dirty_gen++;
    }
    WORK_R_ADD(WR_FZ_CMP_BYTES, vb + ib);
#ifdef SR2_WORK
    if (t_chk)
        sr2_work_r[WR_FZ_NS] += 8 * sr2_work_net(sr2_work_ns() - t_chk);
#endif
    return c;
}
#endif

/* exe 0x4810b0's routine: the n 32-byte vertices at verts are to take mesh_color_fade(from, to,
 * t) (from and to the colour sets' vertex arrays, 32 bytes a vertex); 1 taken (the routine leaves
 * the colours unwritten), 0 not (it writes them, as before) */
int d3d_fade_defer(uint32_t verts, uint32_t from, uint32_t to, uint32_t n, float t)
{
    DCAP(DC_FADE_DEFER, NULL, 0, 5, verts, from, to, n, DCAP_F(t));
#ifdef SR2_FAST_INACCURACY
    fz_alloc();
    if (!freeze_on() || !fade_defer_on() || !n || n > 0x10000u || !(fabsf(t) <= 100.0f))
        return 0;
    const uint32_t at = fd_lower(verts);
    fd_ent *e;
    if (at < fd_n && fd_list[at].v == verts)
        e = &fd_list[at];
    else {
        if (fd_n == FD_MAX) {
            fz_over.fd++;
            return 0;
        }
        memmove(&fd_list[at + 1], &fd_list[at], (fd_n - at) * sizeof fd_list[0]);
        fd_n++;
        e = &fd_list[at];
    }
    e->v = verts, e->from = from, e->to = to, e->n = n, e->t = t;
    (void)fade_gen(verts, 0, 1, n);            /* a new colour generation for the frozen copies */
#ifdef SR2_FREEZE_AUDIT
    fa_note_add(verts, n * 32u);                /* the routine writes the last vertex now: a draw made
                                                   before it, checked a frame late, sees that (2026-11-15) */
#endif
    fd_stat.deferred++;
    return 1;
#else
    (void)verts, (void)from, (void)to, (void)n, (void)t;
    return 0;
#endif
}

#ifndef SR2_FAST_INACCURACY
void d3d_fade_flush(uint32_t lo, uint32_t hi)
{
    (void)lo, (void)hi;
}
void d3d_fade_flush_why(uint32_t lo, uint32_t hi, int why)
{
    (void)lo, (void)hi, (void)why;
}
#endif

/* exe 0x4810b0's routine: the n 32-byte vertices at verts were recoloured (the fades, above) */
void d3d_fade_hint(uint32_t verts, uint32_t n)
{
    DCAP(DC_FADE_HINT, NULL, 0, 2, verts, n);
#ifdef SR2_FAST_INACCURACY
    if (freeze_on() && verts && n) {
        (void)fade_gen(verts, 0, 1, n);
#ifdef SR2_FREEZE_AUDIT
        fa_note_add(verts, n * 32u);
#endif
    }
#else
    (void)verts, (void)n;
#endif
}

/* The game's writers of model vertices (study/wip.md, docs/game/hle/exe/writers.md; owner,
 * 2026-11-14: the code that rewrites the models is the same on every course, find it once):
 * d3d_vertices_written: a writer is about to rewrite [lo, lo + bytes) (exe 0x482080, a gate's
 * texture coordinates): its pages' generations raised, so a mesh there is taken as new at its next
 * draw (sent whole, frozen again three draws later) instead of drawn a frame from its old copy.
 * d3d_vertices_mobile: [v, v + bytes) is rewritten every step (exe 0x414840, 0x484a50, 0x459610,
 * Champagn's, MGameGL 0x10003fb0's composed figure, which is drawn in parts): the meshes on its
 * pages never frozen; forgotten at a stage load. */

void d3d_vertices_written(uint32_t lo, uint32_t bytes)
{
    DCAP(DC_VERTS_WRITTEN, NULL, 0, 2, lo, bytes);
#ifdef SR2_FAST_INACCURACY
#ifdef SR2_FREEZE_AUDIT
    FA_LOG("[audit] notice at frame %u: %u bytes at 0x%08x rewritten (a known writer)\n", fz_frame, bytes, lo);
    fa_note_add(lo, bytes);
#endif
    hle_memory_freed(lo, bytes);
#else
    (void)lo, (void)bytes;
#endif
}

void d3d_vertices_mobile(uint32_t v, uint32_t bytes)
{
    DCAP(DC_VERTS_MOBILE, NULL, 0, 2, v, bytes);
#ifdef SR2_FAST_INACCURACY
    if (!v || !bytes || bytes > (16u << 20))    /* a count read wrong: left to the check */
        return;
    int added = 0;
    for (uint32_t p = v >> 12, e = (uint32_t)(((uint64_t)v + bytes - 1) >> 12); p <= e; p++)
        if (!(fz_mobile[p >> 5] >> (p & 31) & 1))
            fz_mobile[p >> 5] |= 1u << (p & 31), fz_mobile_n++, added = 1, FZ_GEN(5);
#ifdef SR2_FREEZE_AUDIT
    if (added)
        FA_LOG("[audit] notice at frame %u: %u bytes at 0x%08x rewritten every step (a known writer)\n", fz_frame, bytes, v);
    fa_note_add(v, bytes);                      /* its first write may meet a draw made before it */
#else
    (void)added;
#endif
#else
    (void)v, (void)bytes;
#endif
}

