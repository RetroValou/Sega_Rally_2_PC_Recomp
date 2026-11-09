/* d3d/vstat.c — SR2_VSTAT=1: how much of what d3d_draw copies is unchanged (a diagnostic).
 * Part of d3d.c, included there in its place (one translation unit: d3d.c's
 * static state is shared); never compiled alone. */

/* SR2_VSTAT=1 (a diagnostic, any build): how much of what d3d_draw copies
 * each frame is the same as the last time the game drew from that address:
 * the vertices (and indices) by a 64-bit hash of their bytes, per address and
 * size; for the draws lit where they run (d3d_defer_light), their source too.
 * A line every 600 presents; costs a hash of every byte drawn. */
#define VSTAT_SLOTS 65536u
static struct vstat_slot { uint32_t va, n, frame; uint64_t h; } vstat_tab[VSTAT_SLOTS];
static struct {
    int on;
    uint32_t frame, frames, draws;
    uint64_t vb, vsame, vprev, ib, isame, lb, lsrc_same, lsame;
    uint64_t by_fvf_b[4], by_fvf_same[4];
} vst;

static uint64_t vstat_hash(const uint8_t *p, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull ^ n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++)
        h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

/* 1 if (va, n) hashes as the last time it was seen; 2 if also seen the frame before */
static int vstat_seen(uint32_t va, uint32_t n, uint32_t tag)
{
    uint64_t h = vstat_hash((const uint8_t *)hle_ptr(va), n);
    uint32_t k = ((va ^ tag) * 2654435761u ^ n) & (VSTAT_SLOTS - 1);
    struct vstat_slot *old = &vstat_tab[k];
    for (uint32_t probe = 0; probe < 16; probe++, k = (k + 1) & (VSTAT_SLOTS - 1)) {
        struct vstat_slot *e = &vstat_tab[k];
        if (e->va == (va ^ tag) && e->n == n) {
            int r = e->h == h ? (e->frame + 1 >= vst.frame ? 2 : 1) : 0;
            e->h = h, e->frame = vst.frame;
            return r;
        }
        if (!e->n || e->frame < old->frame)
            old = e;
    }
    old->va = va ^ tag, old->n = n, old->h = h, old->frame = vst.frame;   /* new, or the oldest of the window */
    return 0;
}

static void vstat_draw(uint32_t fvf, uint32_t verts, size_t vbytes, uint32_t idx, size_t ibytes, uint32_t light)
{
    int c = fvf == 0x1e2 ? 0 : fvf == 0x1c4 ? 1 : (fvf & 0x10) ? 2 : 3;
    vst.draws++;
    vst.vb += vbytes, vst.by_fvf_b[c] += vbytes;
    int r = vstat_seen(verts, (uint32_t)vbytes, 0);
    if (r)
        vst.vsame += vbytes, vst.by_fvf_same[c] += vbytes;
    if (r == 2)
        vst.vprev += vbytes;
    if (ibytes) {
        vst.ib += ibytes;
        if (vstat_seen(idx, (uint32_t)ibytes, 1))
            vst.isame += ibytes;
    }
    if (light) {
        vst.lb += vbytes;
        if (r)
            vst.lsame += vbytes;
        if (vstat_seen(dl.src + (verts - dl.lo), (uint32_t)vbytes, 2))
            vst.lsrc_same += vbytes;
    }
}

static void vstat_frame(void)
{
    vst.frame++, vst.frames++;
    if (vst.frames < 600)
        return;
    double f = vst.frames, pc = 100.0 / (vst.vb ? (double)vst.vb : 1.0);
    fprintf(stderr, "[vstat] frame %u: %.0f draws, %.1f KB vertices + %.1f KB indices a frame | vertices as the last time at "
                    "their address %.1f%% (drawn the frame before %.1f%%), indices %.1f%% | 0x1e2 %.1f KB %.1f%% same, 0x1c4 "
                    "%.1f KB %.1f%%, normals %.1f KB, other %.1f KB | lit where drawn %.1f KB: its copy same %.1f%%, its source same %.1f%%\n",
            vst.frame, vst.draws / f, vst.vb / f / 1024, vst.ib / f / 1024, vst.vsame * pc, vst.vprev * pc,
            vst.ib ? 100.0 * vst.isame / vst.ib : 0, vst.by_fvf_b[0] / f / 1024,
            vst.by_fvf_b[0] ? 100.0 * vst.by_fvf_same[0] / vst.by_fvf_b[0] : 0, vst.by_fvf_b[1] / f / 1024,
            vst.by_fvf_b[1] ? 100.0 * vst.by_fvf_same[1] / vst.by_fvf_b[1] : 0, vst.by_fvf_b[2] / f / 1024,
            vst.by_fvf_b[3] / f / 1024, vst.lb / f / 1024, vst.lb ? 100.0 * vst.lsame / vst.lb : 0,
            vst.lb ? 100.0 * vst.lsrc_same / vst.lb : 0);
    uint32_t keep = vst.frame;
    memset(&vst, 0, sizeof vst);
    vst.on = 1, vst.frame = keep;
}
