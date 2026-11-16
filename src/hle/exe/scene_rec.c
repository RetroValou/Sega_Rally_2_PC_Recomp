/* exe/scene_rec.c — the scenery items' draw recorded, then replayed instead of being run again
 * (TODO.md NEXT 1, steps (2) and (3); fast builds; spec docs/game/hle/exe/scene_rec.md).
 *
 * In exe 0x46cfc0's item chain (objects.c) the item's draw `[this]`'s +0x64 is MGameGL 0x1000db40
 * (mesh_draw): its MGameGL and MGameD3D work ends in src/dx6's d3d_draw. A record keeps what that
 * draw did: d3d_draw's arguments (d3d_capture_*), the state src/dx6 had at its start (a digest of
 * the render states, texture, viewport and world matrix), and MGameGL's words it sets. When the
 * same item comes again with the renderer's same current material and texture (0x46cdd0 then does
 * nothing), the same digest (mesh_draw's state calls then change nothing) and no lit draw (their
 * deferred lighting reads MGameGL's output, which mesh_draw makes), the draw is replayable: the
 * same d3d_draw calls (src/dx6 makes their headers from the current transform, viewport, fog and
 * freeze, as it would for mesh_draw's calls) and the words set as recorded.
 *
 * Options (hal_option, 0 by default; never in check builds):
 *   scene_verify=1  mesh_draw runs; when the record says replayable, its calls and words are
 *                   compared with what the replay would have done (« [scene] » lines).
 *   scene_skip=1    the replay instead of mesh_draw (with scene_verify=1 too: verify wins).
 * Part of exe_hle.c, included there: one translation unit per module, never compiled alone. */

#ifdef SR2_FAST_INACCURACY
/* the words of the chain's write set, offsets from MGameGL's base (0..13; +0x12958, the lights lit
 * for the item, which 0x1000b520 set just before: lights in reach make mesh_draw take its lit path)
 * and MGameD3D's (the
 * draw path 0x10005170 writes +0x11fc4, +0x12764 and +0x12d64; study/wip.md's WSET list gave
 * MGameD3D's offsets less 0x10000), with the replay's rule: 0 left as it is, 1 the recorded final
 * value, 2 the recorded change added (the counters) */
static const struct { uint8_t gl; uint32_t off; const char *name; } sr_word[] = {
    {1, 0x113F4u, "GL+113f4"}, {1, 0x12910u, "GL+12910"}, {1, 0x12914u, "GL+12914"},
    {1, 0x12918u, "GL+12918"}, {1, 0x1291Cu, "GL+1291c"}, {1, 0x129E8u, "GL+129e8"},
    {1, 0x129ECu, "GL+129ec"}, {1, 0x129F0u, "GL+129f0"}, {1, 0x129F4u, "GL+129f4"},
    {1, 0x12C0Cu, "GL+12c0c"}, {1, 0x12C10u, "GL+12c10"}, {1, 0x12C14u, "GL+12c14"},
    {1, 0x12C18u, "GL+12c18"}, {1, 0x12958u, "GL+12958"},
    {0, 0x11224u, "D3D+11224"}, {0, 0x11238u, "D3D+11238"}, {0, 0x11258u, "D3D+11258"},
    {0, 0x11FC4u, "D3D+11fc4"}, {0, 0x12764u, "D3D+12764"}, {0, 0x12D64u, "D3D+12d64"},
    {0, 0x12D68u, "D3D+12d68"}, {0, 0x12D6Cu, "D3D+12d6c"}, {0, 0x12D70u, "D3D+12d70"},
};
#define SR_WORDS ((int)(sizeof sr_word / sizeof sr_word[0]))
#define SR_SLOTS 16384u
#define SR_ARGS 8                               /* draws kept per item (more: not recorded) */

typedef struct {
    uint32_t item, ok, mat, tex, nargs;
    uint64_t dig;
    d3d_draw_args args[SR_ARGS];
    uint32_t fin[SR_WORDS], dlt[SR_WORDS], pre[SR_WORDS];    /* pre: the words before the draw */
} sr_rec;

static struct {
    int mode;                                   /* 0 off, 1 verify, 2 skip */
    uint32_t glb, d3b;
    sr_rec *t;
    sr_rec *cur;                                /* the item under way: its record, when replayable */
    uint32_t item, mat, tex, before[SR_WORDS];
    uint8_t rule[SR_WORDS];                     /* 0 left, 1 final, 2 change added (scene_rec.md) */
    unsigned long items, pre_differ, replayable, verified, bad_calls, bad_words, bad_changes, bad_lit, skipped, reports;
    unsigned long word_bad[SR_WORDS], word_fin[SR_WORDS], word_dlt[SR_WORDS];
} sr;

static int sr_mode(void)
{
#ifndef SR2_GAME_HLE_CHECK
    static int v = -1;
    if (v < 0) {
        v = hal_option("scene_verify", 0) ? 1 : hal_option("scene_skip", 0) ? 2 : 0;
        if (v)
            fprintf(stderr, "[scene] the scenery items' draws %s\n", v == 1 ? "verified against their record (scene_verify)"
                                                                         : "replayed from their record (scene_skip)");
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
    fprintf(stderr, "[scene] items %lu, a record with other words before %lu, replayable %lu, verified %lu: calls differ %lu, words differ %lu, a state "
            "changed %lu, a lit draw %lu; skipped %lu\n", sr.items, sr.pre_differ, sr.replayable, sr.verified, sr.bad_calls,
            sr.bad_words, sr.bad_changes, sr.bad_lit, sr.skipped);
    for (int i = 0; i < SR_WORDS; i++)
        if (sr.word_bad[i] || sr.rule[i])
            fprintf(stderr, "[scene]   %s: rule %d, differs %lu (final as recorded %lu, change as recorded %lu)\n",
                    sr_word[i].name, sr.rule[i], sr.word_bad[i], sr.word_fin[i], sr.word_dlt[i]);
}

/* before the item's draw (self the renderer, vt its [this]'s vtable, MGameGL's device; esp at the
 * draw's two pushed arguments): 1 when the draw was replayed here (the caller skips it: esp as
 * after its ret 8), else 0 */
static int sr_before(uint32_t self, uint32_t item, uint32_t vt)
{
    const int mode = sr_mode();
    if (!mode)
        return 0;
    if (!sr.glb) {
        sr.glb = MEM32(vt + 0x64) - 0xDB40u;                    /* mesh_draw's entry */
        const uint32_t dev = MEM32(sr.glb + 0x1274Cu);          /* MGameD3D's device, as exe/grid.c */
        sr.d3b = dev ? MEM32(MEM32(dev) + 0xC4) - 0x5170u : 0;
        sr.rule[2] = sr.rule[3] = sr.rule[11] = 1;              /* measured (scene_rec.md) */
        sr.rule[17] = 1, sr.rule[18] = sr.rule[19] = 2;         /* 0x10005170: its result, the index total, the draw count */
        fprintf(stderr, "[scene] MGameGL at 0x%08x, MGameD3D at 0x%08x\n", sr.glb, sr.d3b);
    }
    if (!sr.d3b || MEM32(vt + 0x64) != sr.glb + 0xDB40u) {
        sr.cur = NULL, sr.item = 0;
        return 0;
    }
    sr.items++;
    sr.item = item, sr.mat = MEM32(self + 0x214), sr.tex = MEM32(self + 0x9A80);
    for (int i = 0; i < SR_WORDS; i++)
        sr.before[i] = MEM32(sr_addr(i));
    sr_rec *r = sr_find(item, 0);
    sr.cur = r && r->ok && r->mat == sr.mat && r->tex == sr.tex && r->dig == d3d_state_digest() ? r : NULL;
    for (int i = 0; sr.cur && i < SR_WORDS; i++) /* MGameGL's own state as at the record (not the counters) */
        if (sr.rule[i] != 2 && sr.before[i] != r->pre[i])
            sr.cur = NULL, sr.pre_differ++;
    if (sr.cur)
        sr.replayable++;
    if (sr.cur && mode == 2) {                  /* the replay */
        /* mesh_draw's first call: the device's +0x148 (dev, MGameGL's current matrix), which sets
         * the world matrix (MGameD3D 0x10005dd0: nothing written but the stack); below the draw's
         * two arguments, as a call from here */
        const uint32_t dev = MEM32(sr.glb + 0x1274Cu), s = g_esp - 0x10, e0 = g_esp;
        MEM32(s) = dev, MEM32(s + 4) = MEM32(sr.glb + 0x12C68u);
        call_at(s, icall_must(MEM32(MEM32(dev) + 0x148u), 0x1000DB6Bu));
        g_esp = e0;
        for (uint32_t k = 0; k < r->nargs; k++) {
            const d3d_draw_args *a = &r->args[k];
            /* the static hint MGameGL's draw (hle_d440) gives the freeze around its draw: without
             * it the scenery is copied at every draw instead of sent frozen (the console's first
             * bench of the skip, run63: +7 % a frame, traces equal) */
            d3d_static_hint(a->hint[0], a->hint[1], a->hint[2], a->hint[3]);
            d3d_draw(a->prim, a->fvf, a->verts, a->nv, a->idx, a->ni);
        }
        d3d_static_hint(0, 0, 0, 0);
        for (int i = 0; i < SR_WORDS; i++)
            if (sr.rule[i] == 1)
                MEM32(sr_addr(i)) = r->fin[i];
            else if (sr.rule[i] == 2)
                MEM32(sr_addr(i)) += r->dlt[i];
        if (pow2_hit(&sr.skipped))
            sr_report();
        return 1;
    }
    d3d_capture_begin();
    return 0;
}

static void sr_after(void)
{
    if (!sr_mode() || !sr.item)
        return;
    d3d_capture_info ci;
    (void)d3d_capture_end(&ci);
    uint32_t after[SR_WORDS];
    for (int i = 0; i < SR_WORDS; i++)
        after[i] = MEM32(sr_addr(i));
    sr_rec *r = sr.cur;
    if (r) {                                    /* the record said replayable: was it? */
        sr.verified++;
        if (ci.changes && sr.bad_changes++ < 16)
            fprintf(stderr, "[scene] item 0x%08x: a replayable draw changed a state (%u, the first: %u)\n", sr.item, ci.changes, ci.first);
        if (ci.lit)
            sr.bad_lit++;
        if (ci.nargs != r->nargs || memcmp(ci.args, r->args, ci.nargs * sizeof *ci.args))
            sr.bad_calls++;
        int wbad = 0;
        for (int i = 0; i < SR_WORDS; i++) {
            const uint32_t want = sr.rule[i] == 1 ? r->fin[i] : sr.rule[i] == 2 ? sr.before[i] + r->dlt[i] : sr.before[i];
            sr.word_fin[i] += after[i] == r->fin[i];
            sr.word_dlt[i] += after[i] - sr.before[i] == r->dlt[i];
            if (after[i] != want)
                sr.word_bad[i]++, wbad = 1;
        }
        sr.bad_words += wbad;
        if (pow2_hit(&sr.reports))
            sr_report();
    }
    for (int i = 0; i < SR_WORDS; i++)          /* a word the draw changed without a rule: the run says which */
        if (after[i] != sr.before[i] && !sr.rule[i]) {
            sr.rule[i] = 2;
            fprintf(stderr, "[scene] %s found changed by an item's draw (rule: change added)\n", sr_word[i].name);
        }
    if (!(r = sr_find(sr.item, 1)))
        return;
    /* the world matrix: mesh_draw sets it first, every time (+0x148), and so does the replay; any
     * other transform call is a change. At most that one transform call */
    r->ok = !ci.changes && ci.xforms <= 1 && !ci.lit && ci.nargs && ci.nargs <= SR_ARGS && ci.nargs == ci.calls;
    if (!r->ok)
        return;
    r->mat = sr.mat, r->tex = sr.tex, r->dig = ci.dig, r->nargs = ci.nargs;
    memcpy(r->args, ci.args, ci.nargs * sizeof *ci.args);
    for (int i = 0; i < SR_WORDS; i++)
        r->fin[i] = after[i], r->dlt[i] = after[i] - sr.before[i], r->pre[i] = sr.before[i];
}
#else
#define sr_before(self, item, vt) 0
#define sr_after() ((void)0)
#endif
