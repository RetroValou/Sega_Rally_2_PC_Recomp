/* d3d/cullstat.c — SR2_OPT_CULLSTAT=1 (Vita: `cullstat=1` in options.txt): a diagnostic, never on by
 * default. How many of the 3D draws that reach d3d_draw (so which passed every sphere test) are in
 * fact entirely outside the view frustum, judged on their real vertices.
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's static state is
 * shared); never compiled alone.
 *
 * A draw is « entirely outside » when all its vertices lie beyond the same clip plane (-w <= x <= w,
 * -w <= y <= w, 0 <= z <= w, with world x view x projection as the game set them: Cohen-Sutherland on
 * the whole mesh). That is a lower bound: a mesh outside through two different planes is not counted.
 * « Mostly outside »: not entirely, but under 25 % of its vertices inside. Classes: frozen (fz_mode
 * 2, 4, 5) and the others. « far » = beyond the projection's far plane (z > w).
 *
 * Output on stderr:
 *   [cullstat]  every 600 presents: the averages of those frames, frozen and other (v1).
 *   [cullhist]  every 600 presents, cumulative over the run: the frames grouped by their number of
 *               3D draws (<60, 60-99, 100-149, 150-199, 200+): frames, draws, outside draws, far,
 *               sides, near, mostly outside, and d3d_draw's ~19 us on the outside ones, a frame.
 *   [cullflow]  with a SCENETAG=1 build only (src/dx6/d3d/scenetag.c): the same by the scene's flow
 *               that made the draw (tag 0 outside the scene pass, 1 the course's nodes, 2 bucket 0,
 *               3..14 buckets 1..12, 15 the rest of 0x47bed0, 16 the batch flush).
 *   [cullframe] one line per heavy frame (options cullstat_min, default 150 draws; cullstat_max,
 *               default 300 lines): its draws, the outside ones by plane, the estimate, and
 *               each flow's outside / draws.
 * Costs a pass over every vertex drawn: use it on the PC.
 * What this leaves — the draws inside the view that other geometry hides — is measured on the GPU's
 * verdict by platform/gl/gfx_gl/occstat.c (OCCSTAT=1 build, option occstat=1). */
#define CS_TAGS 17
#define CS_HB 5
typedef struct { uint64_t draws, out, near_, far_, side, most, verts, out_verts; } cs_cnt;
static struct {
    int asked, on;
    uint32_t frames, total, min_draws, max_lines, lines;
    struct {
        uint64_t draws, verts, out, out_near, out_far, out_side, out_verts, most, most_verts;
    } c[2];
    cs_cnt fr, frtag[CS_TAGS];                  /* the frame in progress, and by flow */
    struct { uint64_t frames; cs_cnt s; } hist[CS_HB];
    cs_cnt flow[CS_TAGS];
} cst;

static inline int cullstat_on(void)
{
    if (!cst.asked) {
        cst.asked = 1, cst.on = hal_option("cullstat", 0) != 0;
        cst.min_draws = (uint32_t)hal_option("cullstat_min", 150);
        cst.max_lines = (uint32_t)hal_option("cullstat_max", 300);
    }
    return cst.on;
}

static void cs_add(cs_cnt *t, uint32_t nv, unsigned all, int mostly)
{
    t->draws++, t->verts += nv;
    if (all) {
        t->out++, t->out_verts += nv;
        if (all & 16)
            t->near_++;
        else if (all & 32)
            t->far_++;
        else
            t->side++;
    } else if (mostly) {
        t->most++;
    }
}

static void cs_sum(cs_cnt *t, const cs_cnt *s)
{
    t->draws += s->draws, t->out += s->out, t->near_ += s->near_, t->far_ += s->far_, t->side += s->side;
    t->most += s->most, t->verts += s->verts, t->out_verts += s->out_verts;
}

static int cs_last_out = -1;                    /* the last draw: 1 wholly outside, 0 not, -1 not a 3D draw */
static __attribute__((unused)) void cullstat_draw(const draw_job *j, uint32_t vfrom)   /* fast builds call it */
{
    cs_last_out = -1;
    if (j->pos != 0x2 || !j->nv || j->stride < 12)
        return;
    float m1[16], m[16];
    mul(j->world, view, m1);
    mul(m1, proj, m);
    const uint8_t *p = (const uint8_t *)hle_ptr(vfrom);
    unsigned all = 0x3f;
    uint32_t inside = 0;
    for (uint32_t k = 0; k < j->nv; k++) {
        float v[3];
        memcpy(v, p + (size_t)k * j->stride, sizeof v);
        const float x = v[0] * m[0] + v[1] * m[4] + v[2] * m[8] + m[12];
        const float y = v[0] * m[1] + v[1] * m[5] + v[2] * m[9] + m[13];
        const float z = v[0] * m[2] + v[1] * m[6] + v[2] * m[10] + m[14];
        const float w = v[0] * m[3] + v[1] * m[7] + v[2] * m[11] + m[15];
        const unsigned o = (unsigned)(x < -w) | ((unsigned)(x > w) << 1) | ((unsigned)(y < -w) << 2) |
                           ((unsigned)(y > w) << 3) | ((unsigned)(z < 0.0f) << 4) | ((unsigned)(z > w) << 5);
        all &= o;
        inside += o == 0;
    }
    const int mostly = (uint64_t)inside * 4 < j->nv;
    cs_last_out = all != 0;
    const int cl = (j->fz_mode == 2 || j->fz_mode == 4 || j->fz_mode == 5) ? 0 : 1;
    cst.c[cl].draws++, cst.c[cl].verts += j->nv;
    if (all) {
        cst.c[cl].out++, cst.c[cl].out_verts += j->nv;
        if (all & 16)
            cst.c[cl].out_near++;
        else if (all & 32)
            cst.c[cl].out_far++;
        else
            cst.c[cl].out_side++;
    } else if (mostly) {
        cst.c[cl].most++, cst.c[cl].most_verts += j->nv;
    }
#ifdef SR2_SCENETAG
    const unsigned tg = sr2_scene_tag < CS_TAGS ? sr2_scene_tag : 0;
#else
    const unsigned tg = 0;
#endif
    cs_add(&cst.fr, j->nv, all, mostly);
    cs_add(&cst.frtag[tg], j->nv, all, mostly);
}

/* the frame's end (each present): its line if heavy, its place in the histogram */
static void cs_frame_end(void)
{
    if (!cst.fr.draws)
        return;
    const cs_cnt *f = &cst.fr;
    const int b = f->draws < 60 ? 0 : f->draws < 100 ? 1 : f->draws < 150 ? 2 : f->draws < 200 ? 3 : 4;
    cst.hist[b].frames++;
    cs_sum(&cst.hist[b].s, f);
    for (int t = 0; t < CS_TAGS; t++)
        cs_sum(&cst.flow[t], &cst.frtag[t]);
    if (f->draws >= cst.min_draws && cst.lines < cst.max_lines) {
        cst.lines++;
        fprintf(stderr,
                "[cullframe] present %u: %llu draws | outside %llu (%.1f%%: near %llu, far %llu, sides %llu) | mostly %llu | ~%.2f ms",
                cst.total, (unsigned long long)f->draws, (unsigned long long)f->out, 100.0 * f->out / f->draws,
                (unsigned long long)f->near_, (unsigned long long)f->far_, (unsigned long long)f->side,
                (unsigned long long)f->most, f->out * 19e-3);
#ifdef SR2_SCENETAG
        fprintf(stderr, " | flows (outside/draws):");
        for (int t = 0; t < CS_TAGS; t++)
            if (cst.frtag[t].draws)
                fprintf(stderr, " %d:%llu/%llu", t, (unsigned long long)cst.frtag[t].out,
                        (unsigned long long)cst.frtag[t].draws);
#endif
        fputc('\n', stderr);
    }
    memset(&cst.fr, 0, sizeof cst.fr), memset(cst.frtag, 0, sizeof cst.frtag);
}

static void cullstat_frame(void)
{
    if (!cst.on)
        return;
    cst.total++;
    cs_frame_end();
    if (++cst.frames < 600)
        return;
    const double f = cst.frames;
    static const char *const name[2] = { "frozen", "other" };
    for (int i = 0; i < 2; i++) {
        const typeof(cst.c[0]) *c = &cst.c[i];
        fprintf(stderr,
                "[cullstat] %-6s: %.1f draws a frame (%.0f vertices) | entirely outside %.1f (%.1f%%: near %.1f, far %.1f, sides %.1f; "
                "%.0f vertices) | mostly outside (<25%% inside) %.1f (%.1f%%) | d3d_draw's ~19 us on the outside ones: %.2f ms a frame\n",
                name[i], c->draws / f, c->verts / f, c->out / f, c->draws ? 100.0 * c->out / c->draws : 0, c->out_near / f,
                c->out_far / f, c->out_side / f, c->out_verts / f, c->most / f, c->draws ? 100.0 * c->most / c->draws : 0,
                c->out * 19e-3 / f);
    }
    memset(&cst.c, 0, sizeof cst.c);
    cst.frames = 0;
    static const char *const hb[CS_HB] = { "<60", "60-99", "100-149", "150-199", "200+" };
    for (int b = 0; b < CS_HB; b++) {
        const double n = cst.hist[b].frames ? (double)cst.hist[b].frames : 1.0;
        const cs_cnt *s = &cst.hist[b].s;
        fprintf(stderr,
                "[cullhist] draws %-7s: %llu frames (cumulative) | a frame: %.1f draws, outside %.1f (%.1f%%: far %.1f, sides %.1f, near %.1f), "
                "mostly %.1f | ~%.2f ms\n",
                hb[b], (unsigned long long)cst.hist[b].frames, s->draws / n, s->out / n,
                s->draws ? 100.0 * s->out / s->draws : 0, s->far_ / n, s->side / n, s->near_ / n, s->most / n, s->out * 19e-3 / n);
    }
#ifdef SR2_SCENETAG
    for (int t = 0; t < CS_TAGS; t++)
        if (cst.flow[t].draws)
            fprintf(stderr, "[cullflow] flow %2d: %llu draws, outside %llu (%.1f%%: far %llu, sides %llu, near %llu), mostly %llu (cumulative)\n",
                    t, (unsigned long long)cst.flow[t].draws, (unsigned long long)cst.flow[t].out,
                    100.0 * cst.flow[t].out / cst.flow[t].draws, (unsigned long long)cst.flow[t].far_,
                    (unsigned long long)cst.flow[t].side, (unsigned long long)cst.flow[t].near_,
                    (unsigned long long)cst.flow[t].most);
#endif
}
