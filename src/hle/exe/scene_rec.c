/* exe/scene_rec.c — the scenery items' record and its verify mode (TODO.md NEXT 1 step (2); fast
 * builds, option `scene_verify`, 0 by default: a measure, nothing changes in the game or the
 * picture). Spec: docs/game/hle/exe/scene_rec.md.
 *
 * In exe 0x46cfc0's item chain (objects.c), the item's draw `[this]`'s +0x64 (MGameGL 0x1000db40,
 * mesh_draw) is the part a short-circuit would replace. Around it this file records what the draw
 * did: the draws' headers src/dx6 sent (d3d_capture_*), and the words of MGameGL and MGameD3D the
 * chain writes (measured, study/wip.md « The chain's write set ») before and after. The next time
 * the same item comes with the same current material and texture (0x46cdd0 then does nothing)
 * and a record of a replayable draw (every draw a frozen header alone, no state change), the new
 * draw is compared with the record: what a replay would have had to send and leave.
 * Counted, `[scene]` lines at each power of two of the compared items: the headers' count, each
 * header's bytes but its camera fields (the world matrix, the stage's epoch, the lights), the
 * world matrix against the transform current before the draw, the lights against the record,
 * each word's final value and its change.
 * Part of exe_hle.c, included there: one translation unit per module, never compiled alone. */

#ifdef SR2_FAST_INACCURACY
/* the words: MGameGL's (0..12), MGameD3D's (13..20), offsets from their module's base */
static const struct { uint8_t gl; uint32_t off; const char *name; } sr_word[] = {
    {1, 0x113F4u, "GL+113f4"}, {1, 0x12910u, "GL+12910"}, {1, 0x12914u, "GL+12914"},
    {1, 0x12918u, "GL+12918"}, {1, 0x1291Cu, "GL+1291c"}, {1, 0x129E8u, "GL+129e8"},
    {1, 0x129ECu, "GL+129ec"}, {1, 0x129F0u, "GL+129f0"}, {1, 0x129F4u, "GL+129f4"},
    {1, 0x12C0Cu, "GL+12c0c"}, {1, 0x12C10u, "GL+12c10"}, {1, 0x12C14u, "GL+12c14"},
    {1, 0x12C18u, "GL+12c18"},
    {0, 0x1224u, "D3D+1224"}, {0, 0x1238u, "D3D+1238"}, {0, 0x1258u, "D3D+1258"},
    {0, 0x2764u, "D3D+2764"}, {0, 0x2D64u, "D3D+2d64"}, {0, 0x2D68u, "D3D+2d68"},
    {0, 0x2D6Cu, "D3D+2d6c"}, {0, 0x2D70u, "D3D+2d70"},
};
#define SR_WORDS ((int)(sizeof sr_word / sizeof sr_word[0]))
#define SR_SLOTS 16384u

typedef struct {
    uint32_t item, mat, tex, heads, bytes, cap;
    uint8_t *buf;
    uint32_t fin[SR_WORDS], dlt[SR_WORDS];
} sr_rec;

static struct {
    int on;
    uint32_t glb, d3b;
    sr_rec *t;
    /* the item under way */
    sr_rec *cur;
    uint32_t item, mat, tex, before[SR_WORDS];
    float world[16];
    /* the counts */
    unsigned long items, recorded, compared, equal, n_heads, hdr_bytes, world_cur, lights_eq, lit_heads;
    unsigned long w_fin[SR_WORDS], w_dlt[SR_WORDS], w_none[SR_WORDS], w_wrote[SR_WORDS];
    unsigned long at[1024];                     /* header mismatches by the first differing byte */
    unsigned long reports, broke_draw, broke_change, broke_mode[8];
} sr;

static int sr_on(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static int v = -1;
    if (v < 0) {
        v = hal_option("scene_verify", 0) != 0;
        if (v)
            fprintf(stderr, "[scene] the scenery items' record verified against their draws (scene_verify)\n");
    }
    return v;
#else
    return 0;
#endif
}

static sr_rec *sr_find(uint32_t item, int make)
{
    if (!sr.t && !(sr.t = (sr_rec *)calloc(SR_SLOTS, sizeof *sr.t)))
        return NULL;
    for (uint32_t k = (item * 2654435761u) >> 18, n = 0; n < SR_SLOTS; k = (k + 1) & (SR_SLOTS - 1), n++) {
        if (sr.t[k].item == item)
            return &sr.t[k];
        if (!sr.t[k].item)
            return make ? (sr.t[k].item = item, &sr.t[k]) : NULL;
    }
    return NULL;
}

static uint32_t sr_addr(int i)
{
    return (sr_word[i].gl ? sr.glb : sr.d3b) + sr_word[i].off;
}

static void sr_report(void)
{
    fprintf(stderr, "[scene] items %lu, recorded %lu, compared %lu, all equal but the camera %lu; headers %lu, "
            "their bytes equal %lu, world = the current transform %lu, lit %lu, lights as recorded %lu\n",
            sr.items, sr.recorded, sr.compared, sr.equal, sr.n_heads, sr.hdr_bytes, sr.world_cur, sr.lit_heads, sr.lights_eq);
    fprintf(stderr, "[scene]   a record and the same material and texture, but the draw not replayable this time: "
            "a draw not a frozen header %lu, a state change %lu\n", sr.broke_draw, sr.broke_change);
    for (int i = 0; i < 1024; i++)
        if (sr.at[i])
            fprintf(stderr, "[scene]   header differs first at +0x%x (%s): %lu\n", i, d3d_capture_field((uint32_t)i), sr.at[i]);
    for (int i = 0; i < SR_WORDS; i++)
        fprintf(stderr, "[scene]   %s: the record wrote it %lu; final as recorded %lu, change as recorded %lu, neither %lu\n",
                sr_word[i].name, sr.w_wrote[i], sr.w_fin[i], sr.w_dlt[i], sr.w_none[i]);
}

/* before the item's draw: self the renderer, vt its [this]'s vtable (MGameGL's device) */
static void sr_before(uint32_t self, uint32_t item, uint32_t vt)
{
    if (!sr_on())
        return;
    if (!sr.glb) {
        sr.glb = MEM32(vt + 0x64) - 0xDB40u;                    /* mesh_draw's entry */
        const uint32_t dev = MEM32(sr.glb + 0x1274Cu);          /* MGameD3D's device, as exe/grid.c */
        sr.d3b = dev ? MEM32(MEM32(dev) + 0xC4) - 0x5170u : 0;
        fprintf(stderr, "[scene] MGameGL at 0x%08x, MGameD3D at 0x%08x\n", sr.glb, sr.d3b);
    }
    if (!sr.d3b)
        return;
    sr.items++;
    sr.item = item, sr.mat = MEM32(self + 0x214), sr.tex = MEM32(self + 0x9A80);
    for (int i = 0; i < SR_WORDS; i++)
        sr.before[i] = MEM32(sr_addr(i));
    d3d_get_transform(1, sr.world);
    sr.cur = sr_find(item, 0);
    if (sr.cur && (sr.cur->mat != sr.mat || sr.cur->tex != sr.tex || !sr.cur->heads))
        sr.cur = NULL;
    d3d_capture_begin();
}

static void sr_after(void)
{
    if (!sr_on() || !sr.d3b)
        return;
    d3d_capture_info ci;
    const uint8_t *b = d3d_capture_end(&ci);
    uint32_t after[SR_WORDS];
    for (int i = 0; i < SR_WORDS; i++)
        after[i] = MEM32(sr_addr(i));
    const int replayable = !ci.changes && ci.calls && ci.calls == ci.heads;
    sr_rec *r = sr.cur;
    if (r && !replayable) {                     /* a skip here would have been wrong */
        if (ci.changes)
            sr.broke_change++;
        else
            sr.broke_draw++;
        if (pow2_hit(&sr.reports))
            sr_report();
    }
    if (r && replayable) {                      /* compared with the record */
        sr.compared++;
        int all = r->heads == ci.heads && r->bytes == ci.bytes;
        uint32_t o = 0;
        for (uint32_t h = 0; all && h < ci.heads; h++) {
            uint32_t n;
            memcpy(&n, b + o, 4);
            const uint8_t *x = b + o + 4, *y = r->buf + o + 4;
            sr.n_heads++;
            /* the camera's fields apart: world, the epoch, the lights */
            const uint32_t wa = ci.world_at, ea = ci.epoch_at, la = ci.lights_at < n ? ci.lights_at : n;
            int first = -1;
            for (uint32_t k = 0; k < la && first < 0; k++)
                if ((k < wa || k >= wa + 64) && (k < ea || k >= ea + 4) && x[k] != y[k])
                    first = (int)k;
            if (first < 0)
                sr.hdr_bytes++;
            else
                sr.at[first < 1024 ? first : 1023]++, all = 0;
            if (!memcmp(x + wa, sr.world, 64))
                sr.world_cur++;
            else
                all = 0;
            if (n > la) {
                sr.lit_heads++;
                if (!memcmp(x + la, y + la, n - la))
                    sr.lights_eq++;
            }
            o += 4 + n;
        }
        for (int i = 0; i < SR_WORDS; i++) {      /* each rule counted on its own */
            const int fin = after[i] == r->fin[i], dlt = after[i] - sr.before[i] == r->dlt[i];
            sr.w_wrote[i] += r->dlt[i] != 0;
            sr.w_fin[i] += fin, sr.w_dlt[i] += dlt;
            if (!fin && !dlt)
                sr.w_none[i]++, all = 0;
        }
        if (all)
            sr.equal++;
        if (pow2_hit(&sr.reports))
            sr_report();
    }
    if (!replayable) {                          /* the item's record forgotten */
        if ((r = sr_find(sr.item, 0)))
            r->heads = 0;
        return;
    }
    if (!(r = sr_find(sr.item, 1)))
        return;
    if (r->cap < ci.bytes) {
        uint8_t *nb = (uint8_t *)realloc(r->buf, ci.bytes);
        if (!nb) {
            r->heads = 0;
            return;
        }
        r->buf = nb, r->cap = ci.bytes;
    }
    if (!r->heads)
        sr.recorded++;
    memcpy(r->buf, b, ci.bytes);
    r->bytes = ci.bytes, r->heads = ci.heads, r->mat = sr.mat, r->tex = sr.tex;
    for (int i = 0; i < SR_WORDS; i++)
        r->fin[i] = after[i], r->dlt[i] = after[i] - sr.before[i];
}
#else
#define sr_before(self, item, vt) ((void)0)
#define sr_after() ((void)0)
#endif
