/* exe/particles.c — a strip of vertices along a list of nodes (0x425170).
 * Part of exe_hle.c, included there: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */
#include "../../game/strip.c"   /* the kernels (readable layer) */
#include "../../game/particles.c"

#define S_FLD(v) fp_push_impl(g_st, &g_fp_top, (double)(v))
#define S_POP() fp_pop_impl(g_st, &g_fp_top)

/* exe:0x46b880 (out, in, angle) as its lifted code leaves the machine, its return slot at sp:
 * eax out, edx and ecx the table's pair, xmm0-4 (the lanes above 0 zero), the 12 bytes at out */
static void turn_at(uint32_t sp)
{
    const uint32_t out = MEM32(sp + 4), in = MEM32(sp + 8), ang = MEM32(sp + 0xC) & 0xFFFFu;
    const uint32_t t0a = 0x5BA000u + 8u * ang, t1a = t0a + 4u;
    const float x = hle_f32(in), y = hle_f32(in + 4), z = hle_f32(in + 8), t0 = hle_f32(t0a), t1 = hle_f32(t1a);
    const vec3f r = strip_turn(0x5BA000u, ang, (vec3f){x, y, z});   /* the kernel */
    xmm_t x0, x1, x2, x3, x4;
    memset(&x0, 0, sizeof x0), x1 = x0, x2 = x0, x3 = x0, x4 = x0;
    x0.f32[0] = r.x, x1.f32[0] = y, x2.f32[0] = r.z;
    x3.f32[0] = (float)(x * t1), x4.f32[0] = (float)(x * t0);
    g_xmm[0] = x0, g_xmm[1] = x1, g_xmm[2] = x2, g_xmm[3] = x3, g_xmm[4] = x4;
    hle_touch(out, 12);
    hle_put_f32(out, r.x), hle_put_f32(out + 4, r.y), hle_put_f32(out + 8, r.z);
    g_eax = out, g_edx = t0a, g_ecx = t1a;
    g_flag_k = FK_TEST, g_flag_a = MEM32(sp + 0xC), g_flag_b = 0xFFFFu, g_flag_cf = 0;   /* and ecx, 0xffff */
}

/* the x87 work of one node, replayed for the last one drawn (each node's pushes and pops reach the
 * same three slots below the top, so the last one's leave them as the target does): the node's
 * inputs as they were before it, its kernel's results */
typedef struct {
    float x, y0, z, g, lim, w, f20, half;
    int five;
} strip_x87;

static void strip_replay(const strip_x87 *r, const strip_consts *k, const strip_node_out *o)
{
    S_FLD(r->y0);
    g_st[0] -= (double)r->g;                    /* h */
    if (o->clamped) {
        S_POP();                                /* fstp st(0) */
        S_FLD(r->g);
        g_st[0] += (double)r->lim;
        S_POP();                                /* fst [edi + 4]; fstp [esi + 0x10] */
    } else {
        S_POP();                                /* fcomp [0x49533c] */
        if (o->damped) {
            S_FLD(r->f20);
            g_st[0] *= (double)k->damp;
            S_POP();
        }
        S_FLD(k->lift);
        g_st[0] += (double)r->y0;
        S_POP();
    }
    S_FLD(o->y);
    g_st[0] -= (double)r->g;                    /* h2 */
    S_FLD(r->w);
    S_FLD(g_st[1]);                             /* fld st(1) */
    S_POP(), S_POP();                           /* fcompp */
    {
        const double h2 = g_st[0], w = (double)r->w;
        if (!(h2 < w || h2 != h2 || w != w)) {  /* C0 clear: the half-width is w */
            S_POP();                            /* fstp st(0); fld [esi + 0x40] */
            S_FLD(r->w);
        }
    }
    S_POP();                                    /* fstp [esp + 0x18] */
    if (r->five) {
        S_FLD(r->half);
        g_st[0] *= (double)k->wide;
        S_POP();
        const double ys[2] = {(double)o->y, (double)o->y};
        S_FLD(r->x), g_st[0] -= (double)o->b.x, S_POP();
        S_FLD(ys[0]), g_st[0] -= (double)r->g, g_st[0] *= (double)k->mid, g_st[0] += (double)r->g, S_POP();
        S_FLD(r->z), g_st[0] -= (double)o->b.z, S_POP();
        S_FLD(o->b.x), g_st[0] += (double)r->x, S_POP();
        S_FLD(ys[1]), g_st[0] -= (double)r->g, g_st[0] *= (double)k->mid, g_st[0] += (double)r->g, S_POP();
        S_FLD(o->b.z), g_st[0] += (double)r->z, S_POP();
    }
    S_FLD(r->x), g_st[0] -= (double)o->a.x, S_POP();
    S_FLD(k->lift), g_st[0] += (double)r->g, S_POP();
    S_FLD(r->z), g_st[0] -= (double)o->a.z, S_POP();
    S_FLD(o->a.x), g_st[0] += (double)r->x, S_POP();
    S_FLD(k->lift), g_st[0] += (double)r->g, S_POP();
    S_FLD(o->a.z), g_st[0] += (double)r->z, S_POP();
}

/* exe:0x425170 (ecx this, first node) thiscall ret 4: a strip of vertices along the list of
 * nodes from the argument (by +8, at most 40, while their +0x50 is 1), each node through the
 * 3D device's +0xe8 (the current matrix) and +0xf8 (its visibility, the sphere's radius the w
 * the transform leaves: the target's); a node not visible ends the strip unless [0x4d6498] is
 * set. Each node drawn: its height clamped or its vertical velocity damped, and 3 or 5 ([0x4b1dd0]) vertices
 * at [this + 0x20] (src/game/strip.c strip_node_build). Then, more than two nodes' vertices
 * made, one more slice extrapolated from the last two at the next node's x and ground; the index
 * and vertex counts at [[this + 0x2c] + 0x10] and + 0xc. Every stack slot, register, xmm, flag and
 * x87 slot as the lifted code leaves them: the device's methods natively (dev_call), 0x46b880
 * inline, the nodes' x87 arithmetic by the kernel with the last node's pushes and pops replayed. */
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
/* `strip_c2` (fast builds, 1 by default; 2026-12-04, particles.md « The strips on core 2 »): the
 * draw pass of the particles (exe 0x424fd0, lifted) calls this routine for each block's candidate
 * heads in a fixed order. The whole sequence is posted to the auxiliary worker (core 2 on the PS
 * Vita) early in the frame, from race_frame_draw 0x418b00 after 0x418f30 (stc_kick: the nodes and
 * the device's matrix and planes are final from there to the pass, strip_probe, particles.md),
 * so that it runs while core 0 draws the scene: the same candidates, the same nodes, the same
 * kernel, the 3D device's +0xe8 and +0xf8 (MGameGL 0x1000fa80, 0x10003da0/0x10003bf0) from a
 * snapshot of their matrix and planes. Core 0 then only takes each call's result in order: the
 * clamp and damping written to the nodes (by core 0, as the call is taken: a pass that does not
 * come leaves the nodes alone), the vertices copied into the pass's buffer, the counts, eax. What it no longer leaves (the frame's slots below esp, the x87 slots below the
 * top, xmm0-2, ebx-edi's scratch values inside) its caller does not read: 0x424fd0 tests eax and
 * reads its own frame. Same bits as the lifted code by construction; checked by the traces (each
 * call's head, its flag [0x4d6498] and the device state compared with the job's: at a difference
 * the job is dropped and the rest of the pass runs on core 0). */
#define SC_CALLS 96                             /* calls a pass the job prepares (more: core 0's own path) */
#define SC_VERTS 210                            /* 40 nodes of five vertices, and the extra slice */
typedef struct {
    uint32_t head, flag, eax, nv, nw;
    struct { uint32_t node; float y; int clamped; } w[40];   /* the nodes' writes, applied by core 0 */
    uint32_t v[SC_VERTS][3];
} stc_rec;
static struct {
    uint32_t self, five, ncalls;                /* the pass: the object, [0x4b1dd0], the calls prepared */
    strip_consts k;
    sprite_snap s;                              /* top, z_near, z_far, side_k, plane only */
    float top[16];
    uint32_t next;                              /* core 0: the next call to take */
    int posted, used;                           /* a job posted this frame; its pass begun */
    volatile uint32_t made;                     /* core 2: calls made (release) */
    volatile int busy;
    stc_rec r[SC_CALLS];
} stc;
static unsigned long stc_passes, stc_taken, stc_waits, stc_own, stc_bad, stc_drop, stc_kicks;
static uint32_t stc_last_self, stc_last_vt;
static unsigned long stc_seen;                 /* stc_kicks at the last call of the routine */

static int stc_on(void)
{
    static int v = -1;
    if (v < 0) {
        v = hal_option("strip_c2", 1) != 0;
        if (v)
            fprintf(stderr, "[hle] exe 0x425170: the particles' strips built on the auxiliary worker (strip_c2)\n");
    }
    return v;
}

/* one call of the routine on (head, flag), its result in *o (nothing of the machine) */
static void stc_build(stc_rec *o, uint32_t head, uint32_t flag)
{
    const uint32_t cnt = stc.five;
    uint32_t esi = head, ebp = 0, nv = 0;
    o->head = head, o->flag = flag, o->nw = 0;
    for (uint32_t ebx = 0; ebx < 0x28u; ) {
        if (MEM32(esi + 0x50) != 1)
            break;
        const strip_node *n = GUEST(strip_node, esi);
        float va[4];
        sp_transform(stc.top, n->position, va);
        const int vis = sp_visible(&stc.s, va[0], va[1], va[2], va[3]);   /* 0x10003da0, 0x10003bf0 */
        if (!vis && !flag)
            break;
        const strip_node_out no = strip_node_build(n, &stc.k, cnt == 5);
        if (no.clamped || no.damped) {
            o->w[o->nw].node = esi, o->w[o->nw].clamped = no.clamped;
            o->w[o->nw].y = no.clamped ? no.y : no.velocity_y;
            o->nw++;
        }
        if (nv + cnt > SC_VERTS - 5)
            break;                              /* (not reached: 40 nodes of five) */
        o->v[nv][0] = MEM32(esi + 0xC);
        memcpy(&o->v[nv][1], &no.v[0].y, 4);
        o->v[nv][2] = MEM32(esi + 0x14);
        nv++;
        if (cnt == 5)
            for (int v = 1; v <= 2; v++, nv++)
                memcpy(o->v[nv], &no.v[v], 12);
        for (int v = 0; v < 2; v++, nv++)
            memcpy(o->v[nv], &no.v[no.count - 2 + v], 12);
        esi = MEM32(esi + 8);
        ebp += cnt;
        ebx++;
    }
    uint32_t eax = 0;
    if (ebp > cnt + cnt) {                      /* one more slice at the node that ended the list */
        const uint32_t c = nv - cnt, pr = c - cnt;
        float zc, zp;
        memcpy(&zc, &o->v[c][2], 4), memcpy(&zp, &o->v[pr][2], 4);
        double st;
        if (!flag)
            st = (double)zc - ((double)zp - (double)zc);
        else
            st = ((double)zc - (double)zp) + (double)zp;
        const float z = (float)st;
        for (uint32_t i = 0; i < cnt; i++, nv++) {
            o->v[nv][0] = MEM32(esi + 0xC), o->v[nv][1] = MEM32(esi + 0x2C);
            memcpy(&o->v[nv][2], &z, 4);
        }
        ebp += cnt;
        eax = cnt == 3 ? ebp * 4 - 0xC : ((ebp - 5) / 5) * 24u;
    }
    o->eax = eax, o->nv = nv;
}

/* core 2: the pass of 0x424fd0, its candidates in its order (each block's nodes whose state is 1
 * and whose +0 is 0, until one gives a non-zero eax) */
static void stc_run(void *unused)
{
    (void)unused;
    uint32_t m = 0;
    for (uint32_t b = 0; b < 20 && m < SC_CALLS; b++) {
        const uint32_t blk = MEM32(stc.self + 0x440 + 4 * b);
        if (!blk)
            continue;
        for (uint32_t j = 0; j < 40 && m < SC_CALLS; j++) {
            const uint32_t node = blk + 0x54 * j;
            if (MEM32(node + 0x50) != 1 || MEM32(node))
                continue;
            stc_build(&stc.r[m], node, b < 2);
            __atomic_store_n(&stc.made, ++m, __ATOMIC_RELEASE);
            if (stc.r[m - 1].eax)
                break;
        }
    }
    stc.ncalls = m;
    __atomic_store_n(&stc.busy, 0, __ATOMIC_RELEASE);
}

static void stc_join(void)
{
    while (__atomic_load_n(&stc.busy, __ATOMIC_ACQUIRE))
        __asm__ __volatile__("" ::: "memory");
    stc.posted = 0;
}

/* the device state the job's snapshot holds, read from the guest */
static int stc_snap(uint32_t glb, float top[16], sprite_snap *s)
{
    memcpy(top, (const void *)ADDR(MEM32(glb + 0x12C68u)), 64);
    s->z_near = hle_f32(glb + 0x128E0u), s->z_far = hle_f32(glb + 0x128E4u), s->side_k = hle_f32(glb + 0x12940u);
    static const uint32_t pl[4] = {0x1289Cu, 0x128A0u, 0x12898u, 0x12894u};
    for (int k = 0; k < 4; k++) {
        const uint32_t p = MEM32(glb + pl[k]);
        s->plane[k][0] = hle_f32(p), s->plane[k][1] = hle_f32(p + 4);
    }
    return 1;
}

/* strip_probe (diagnostic, fast builds, 2026-12-04): where in the frame the pass's inputs are final.
 * stc_mark(tag) keeps a hash of the device's matrix and planes and of the particle object's nodes;
 * the pass's first call compares its own with each mark of the frame (tag 0 starts a frame). The
 * counts on stderr say from which point a job posted there would have had the pass's inputs. */
static int sp_probe = -1;
static uint32_t sp_self;                     /* the particle object, from the last pass */
static struct { uint32_t tag; uint64_t dev, nodes; } sp_mark[48];
static unsigned sp_n, sp_done;
static struct { uint32_t tag; unsigned long seen, dev, nodes, both; } sp_stat[48];
static unsigned sp_nstat;
static unsigned long sp_passes;

static uint64_t sp_fnv(const void *p, size_t n, uint64_t h)
{
    const unsigned char *b = p;
    while (n--)
        h = (h ^ *b++) * 0x100000001B3ull;
    return h;
}

static uint64_t sp_dev_hash(void)
{
    const uint32_t dev = MEM32(0x50B114u);
    if (!dev)
        return 0;
    const uint32_t vt = MEM32(dev), glb = MEM32(vt + 0xE8) - 0xFA80u;
    if (MEM32(vt + 0xF8) != glb + 0x3DA0u)
        return 0;
    float top[16];
    sprite_snap s;
    stc_snap(glb, top, &s);
    uint64_t h = sp_fnv(top, 64, 0xCBF29CE484222325ull);
    h = sp_fnv(&s.z_near, 4, h), h = sp_fnv(&s.z_far, 4, h), h = sp_fnv(&s.side_k, 4, h);
    return sp_fnv(s.plane, sizeof s.plane, h);
}

static uint64_t sp_node_hash(uint32_t self)
{
    uint64_t h = 0xCBF29CE484222325ull;
    if (!self)
        return 0;
    for (uint32_t b = 0; b < 20; b++) {
        const uint32_t blk = MEM32(self + 0x440 + 4 * b);
        h = sp_fnv(&blk, 4, h);
        if (blk)
            h = sp_fnv((const void *)ADDR(blk), 40 * 0x54, h);
    }
    return sp_fnv(&(uint32_t){MEM32(0x4B1DD0u)}, 4, h);
}

void stc_mark(uint32_t tag)
{
    if (sp_probe < 0)
        sp_probe = hal_option("strip_probe", 0) != 0;
    if (!sp_probe)
        return;
    if (tag == 0)
        sp_n = 0, sp_done = 0;
    if (sp_n < 48)
        sp_mark[sp_n].tag = tag, sp_mark[sp_n].dev = sp_dev_hash(), sp_mark[sp_n].nodes = sp_node_hash(sp_self), sp_n++;
}

static void sp_pass(uint32_t self)
{
    if (sp_probe <= 0 || sp_done)
        return;
    sp_done = 1;
    if (self != sp_self) {                     /* the object's first pass (or a new one): the nodes' marks are not its */
        sp_self = self;
        return;
    }
    const uint64_t d = sp_dev_hash(), nd = sp_node_hash(self);
    for (unsigned i = 0; i < sp_n; i++) {
        unsigned k = 0;
        while (k < sp_nstat && sp_stat[k].tag != sp_mark[i].tag)
            k++;
        if (k == sp_nstat) {
            if (sp_nstat == 48)
                continue;
            sp_stat[sp_nstat++].tag = sp_mark[i].tag;
        }
        const int a = sp_mark[i].dev == d, b = sp_mark[i].nodes == nd;
        sp_stat[k].seen++, sp_stat[k].dev += a, sp_stat[k].nodes += b, sp_stat[k].both += a && b;
    }
    if (!(++sp_passes & 1023)) {
        fprintf(stderr, "[probe] strip_probe: %lu passes; mark: seen, matrix+planes equal, nodes equal, both\n", sp_passes);
        for (unsigned k = 0; k < sp_nstat; k++)
            fprintf(stderr, "[probe]   %08x: %lu %lu %lu %lu\n", sp_stat[k].tag, sp_stat[k].seen, sp_stat[k].dev,
                    sp_stat[k].nodes, sp_stat[k].both);
    }
}

static void stc_report(void)
{
    fprintf(stderr, "[hle] strip_c2: %lu passes from the job, %lu calls taken, %lu waited for, %lu on core 0, "
            "%lu jobs dropped, %lu differed\n", stc_passes, stc_taken, stc_waits, stc_own, stc_drop, stc_bad);
}

/* the device is MGameGL's and the sections' far test is off: the job's +0xe8 and +0xf8 hold */
static int stc_device(uint32_t *glb)
{
    const uint32_t dev = MEM32(0x50B114u);
    if (!dev)
        return 0;
    const uint32_t vt = MEM32(dev);
    *glb = MEM32(vt + 0xE8) - 0xFA80u;
    return MEM32(vt + 0xF8) == *glb + 0x3DA0u && !d3d_sections_test;
}

/* the job given up: core 0 does not wait for it (it writes nothing of the guest; its records are
 * read again only after a join: the next kick, 0x424e90) */
static void stc_drop_job(void)
{
    stc.posted = 0;
    stc_drop++;
}

/* race_frame_draw 0x418b00, after 0x418f30 (raceframe.c): the pass's job posted when the routine
 * was called in the last frame, on the same object */
void stc_kick(void)
{
    if (!stc_on())
        return;
    if (stc.posted)
        stc_drop_job();                          /* the last frame's job without its pass */
    if (__atomic_load_n(&stc.busy, __ATOMIC_ACQUIRE))
        stc_join();                              /* a job given up still running: its records are reused */
    const unsigned long kick = ++stc_kicks;
    uint32_t glb;
    if (stc_seen != kick - 1 || !stc_last_self || MEM32(stc_last_self) != stc_last_vt || !stc_device(&glb))
        return;
    stc.self = stc_last_self, stc.five = MEM32(0x4B1DD0u);
    if (stc.five != 3 && stc.five != 5)
        return;
    stc.k = (strip_consts){hle_f32(0x49533Cu), hle_f32(0x4953B0u), hle_f32(0x4B1E70u), hle_f32(0x49ACECu),
                          hle_f32(0x49B4F8u), 0x5BA000u};
    stc_snap(glb, stc.top, &stc.s);
    stc.next = 0, stc.ncalls = SC_CALLS + 1, stc.made = 0, stc.used = 0, stc.busy = 1;
    if (hal_aux_post(stc_run, NULL) != 0) {
        stc.busy = 0;                            /* the ring full: core 0 this frame */
        return;
    }
    stc.posted = 1;
}

/* 1 done (the call's result taken), 0 the routine's own path */
static int stc_try(uint32_t sp, uint32_t self, uint32_t head)
{
    if (!stc_on())
        return 0;
    stc_last_self = self, stc_last_vt = MEM32(self), stc_seen = stc_kicks;
    if (!stc.posted)
        return stc_own++, 0;
    uint32_t glb;
    if (self != stc.self || !stc_device(&glb)) {
        stc_drop_job();
        return stc_own++, 0;
    }
    if (!stc.used) {
        stc.used = 1;
        stc_passes++;
        if (!(stc_passes & (stc_passes - 1)))
            stc_report();
    }
    const uint32_t i = stc.next;
    if (__atomic_load_n(&stc.made, __ATOMIC_ACQUIRE) <= i) {
        stc_waits++;
        while (__atomic_load_n(&stc.made, __ATOMIC_ACQUIRE) <= i && __atomic_load_n(&stc.busy, __ATOMIC_ACQUIRE))
            __asm__ __volatile__("" ::: "memory");
        if (__atomic_load_n(&stc.made, __ATOMIC_ACQUIRE) <= i) {   /* past the calls prepared */
            stc.posted = 0;
            return stc_own++, 0;
        }
    }
    const stc_rec *o = &stc.r[i];
    float top[16];
    sprite_snap s;
    stc_snap(glb, top, &s);
    const int d_head = o->head != head, d_flag = o->flag != MEM32(0x4D6498u), d_top = memcmp(top, stc.top, 64) != 0,
              d_pl = memcmp(&s.z_near, &stc.s.z_near, 4) || memcmp(&s.z_far, &stc.s.z_far, 4) ||
                     memcmp(&s.side_k, &stc.s.side_k, 4) || memcmp(s.plane, stc.s.plane, sizeof s.plane);
    if (d_head || d_flag || d_top || d_pl) {     /* the rest of the pass on core 0 */
        if (stc_bad++ < 8)
            fprintf(stderr, "[hle] strip_c2: call %u of a pass differs from the job's (head %d flag %d matrix %d planes %d); "
                    "core 0 takes the pass\n", i, d_head, d_flag, d_top, d_pl);
        stc_drop_job();
        return stc_own++, 0;
    }
    stc.next = i + 1;
    stc_taken++;
    for (uint32_t w = 0; w < o->nw; w++) {
        if (o->w[w].clamped) {
            MEM32(o->w[w].node + 0x20) = 0;
            hle_put_f32(o->w[w].node + 0x10, o->w[w].y);
        } else
            hle_put_f32(o->w[w].node + 0x20, o->w[w].y);
    }
    MEM32(MEM32(self + 0x24)) = MEM32(head + 0x48);
    uint32_t edi = MEM32(self + 0x20);
    for (uint32_t v = 0; v < o->nv; v++, edi += 0x20)
        MEM32(edi) = o->v[v][0], MEM32(edi + 4) = o->v[v][1], MEM32(edi + 8) = o->v[v][2];
    const uint32_t list = MEM32(self + 0x2C);
    MEM32(list + 0x10) = o->eax;
    MEM32(list + 0xC) = o->nv;
    g_eax = o->eax, g_ecx = list, g_edx = list;
    const uint32_t E = sp - 0x58;
    g_flag_k = FK_ADD, g_flag_a = E + 0x10, g_flag_b = 0x48, g_flag_cf = (uint32_t)(E + 0x10 + 0x48u < E + 0x10);
    g_esp = sp + 8;
    return 1;
}
#endif

static int hle_425170(void)
{
    const uint32_t sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    sp_pass(g_ecx);
    if (stc_try(sp, g_ecx, MEM32(sp + 4)))
        return 1;
#endif
    const uint32_t self = g_ecx, ebx0 = g_ebx, ebp0 = g_ebp, esi0 = g_esi, edi0 = g_edi;
    const uint32_t E = sp - 0x58;               /* esp after sub esp, 0x48 and the four pushes */
    MEM32(sp - 0x4C) = ebx0, MEM32(sp - 0x50) = ebp0, MEM32(sp - 0x54) = esi0, MEM32(sp - 0x58) = edi0;
    const strip_consts k = {hle_f32(0x49533Cu), hle_f32(0x4953B0u), hle_f32(0x4B1E70u), hle_f32(0x49ACECu),
                            hle_f32(0x49B4F8u), 0x5BA000u};
    uint32_t esi = MEM32(sp + 4), edi = MEM32(self + 0x20), ebp = 0, ebx = 0, eax = MEM32(self + 0x24), ecx, edx;
    MEM32(E + 0x14) = self;
    ecx = MEM32(esi + 0x48);
    hle_touch(eax, 4);
    MEM32(eax) = ecx;
    edx = MEM32(0x4B1DD0u);
    MEM32(E + 0x38) = 0, MEM32(E + 0x3C) = 0, MEM32(E + 0x40) = 0, MEM32(E + 0x44) = 0x3F000000u;
    strip_x87 last = {0};                      /* set with `drawn` */
    strip_node_out last_o = {0};
    int drawn = 0;
    for (;;) {
        if (MEM32(esi + 0x50) != 1)
            goto end;
        {                                       /* the next node fetched while this one is built (2026-11-20, run78) */
            const uint32_t nx = MEM32(esi + 8);
            if (nx) {
                __builtin_prefetch((const void *)ADDR(nx));
                __builtin_prefetch((const void *)ADDR(nx + 0x40));
            }
        }
        MEM32(E + 0x48) =MEM32(esi + 0xC), MEM32(E + 0x4C) = MEM32(esi + 0x10), MEM32(E + 0x50) = MEM32(esi + 0x14);
        {                                       /* the device's +0xe8 (&L38, &L48) and +0xf8 (&L38) */
            const uint32_t dev = MEM32(0x50B114u), vt = MEM32(dev);
            g_ebx = ebx, g_ebp = ebp, g_esi = esi, g_edi = edi;
            MEM32(E - 4) = E + 0x48, MEM32(E - 8) = E + 0x38, MEM32(E - 0xC) = dev;
            g_eax = dev, g_edx = vt, g_ecx = E + 0x38, g_esp = E - 0xC;
            dev_call(MEM32(vt + 0xE8), 0x004251D9u);
            const uint32_t dev2 = MEM32(0x50B114u), vt2 = MEM32(dev2);
            MEM32(E - 4) = E + 0x38, MEM32(E - 8) = dev2;
            g_eax = dev2, g_edx = vt2, g_ecx = E + 0x38, g_esp = E - 8;
            g_ebx = ebx, g_ebp = ebp, g_esi = esi, g_edi = edi;
            dev_call(MEM32(vt2 + 0xF8), 0x004251ECu);
#ifndef SR2_GAME_HLE_CHECK
            {                                   /* `f8_force` (a diagnostic, 0 by default): every node « visible »
                                                   (analysis/exe/visibility_logic.md, the control) */
                static int f8 = -1;
                if (f8 < 0)
                    f8 = hal_option("f8_force", 0) != 0;
                if (f8)
                    g_eax = 1, hle_flags_test(1);
            }
#endif
        }
        if (!g_eax) {
            g_eax = MEM32(0x4D6498u);
            hle_flags_test(g_eax);
            if (!g_eax) {
                edx = MEM32(0x4B1DD0u);
                goto end;
            }
        }
        const strip_node *n = GUEST(strip_node, esi);
        const int five = MEM32(0x4B1DD0u) == 5;
        strip_x87 r = {n->position[0], n->position[1], n->position[2], n->ground, n->clamp_height, n->half_width,
                       n->velocity[1], 0.0f, five};
        const strip_node_out o = strip_node_build(n, &k, five);   /* the kernel */
        r.half = o.half;
        hle_touch(edi, 12);
        MEM32(edi) = MEM32(esi + 0xC);          /* the top: x, its height, z */
        hle_put_f32(edi + 4, o.v[0].y);
        if (o.clamped) {
            hle_touch(esi + 0x10, 4), hle_touch(esi + 0x20, 4);
            MEM32(esi + 0x20) = 0;
            hle_put_f32(esi + 0x10, o.y);
        } else if (o.damped) {
            hle_touch(esi + 0x20, 4);
            hle_put_f32(esi + 0x20, o.velocity_y);
        }
        MEM32(edi + 8) = MEM32(esi + 0x14);
        /* the frame's slots, as the target leaves them before 0x46b880 */
        const uint32_t l24 = MEM32(E + 0x24);
        hle_put_f32(E + 0x18, o.half);
        MEM32(E + 0x1C) = 0, MEM32(E + 0x20) = 0;
        MEM32(E + 0x28) = MEM32(E + 0x18), MEM32(E + 0x2C) = 0, MEM32(E + 0x30) = 0, MEM32(E + 0x34) = l24;
        edi += 0x20;
        MEM32(E - 4) = MEM32(esi + 0x34), MEM32(E - 8) = E + 0x18, MEM32(E - 0xC) = E + 0x18, MEM32(E - 0x10) = RECOMP_RETADDR;
        turn_at(E - 0x10);                      /* the half-width turned: L18..L20 = o.a */
        if (five) {
            hle_put_f32(E + 0x28, (float)((double)o.half * (double)k.wide));
            MEM32(E - 4) = MEM32(esi + 0x34), MEM32(E - 8) = E + 0x28, MEM32(E - 0xC) = E + 0x28, MEM32(E - 0x10) = RECOMP_RETADDR;
            turn_at(E - 0x10);                  /* L28..L30 = o.b */
            hle_touch(edi, 0x40);
            for (int v = 1; v <= 2; v++) {
                hle_put_f32(edi + 0x20u * (uint32_t)(v - 1), o.v[v].x);
                hle_put_f32(edi + 0x20u * (uint32_t)(v - 1) + 4, o.v[v].y);
                hle_put_f32(edi + 0x20u * (uint32_t)(v - 1) + 8, o.v[v].z);
            }
            edi += 0x40;
        }
        hle_touch(edi, 0x40);
        for (int v = 0; v < 2; v++) {
            const vec3f *p = &o.v[o.count - 2 + v];
            hle_put_f32(edi + 0x20u * (uint32_t)v, p->x), hle_put_f32(edi + 0x20u * (uint32_t)v + 4, p->y);
            hle_put_f32(edi + 0x20u * (uint32_t)v + 8, p->z);
        }
        edi += 0x40;
        last = r, last_o = o, drawn = 1;
        edx = MEM32(0x4B1DD0u);
        esi = MEM32(esi + 8);
        ebp += edx;
        ebx++;
        if ((int32_t)ebx >= 0x28)
            goto end;
    }
end:
    if (drawn)
        strip_replay(&last, &k, &last_o);       /* the x87 slots as the last node's work leaves them */
    eax = edx + edx;
    if (ebp > eax) {                            /* one more slice, extrapolated from the last two */
        eax = edx << 5;
        ecx = edi - eax;
        const uint32_t prev = ecx - eax;
        MEM32(E + 0x5C) = MEM32(esi + 0xC);
        MEM32(E + 0x10) = MEM32(esi + 0x2C);
        if (!MEM32(0x4D6498u)) {
            S_FLD(hle_f32(prev + 8));
            g_st[0] -= (double)hle_f32(ecx + 8);
            g_st[0] = (double)hle_f32(ecx + 8) - g_st[0];
        } else {
            S_FLD(hle_f32(ecx + 8));
            g_st[0] -= (double)hle_f32(prev + 8);
            g_st[0] += (double)hle_f32(prev + 8);
        }
        ecx = 0;
        if ((int32_t)edx > 0) {
            hle_touch(edi, 32u * edx);
            for (uint32_t a = edi + 8; (int32_t)ecx < (int32_t)edx; ecx++, a += 0x20) {
                MEM32(a - 8) = MEM32(E + 0x5C);
                MEM32(a - 4) = MEM32(E + 0x10);
                hle_put_f32(a, (float)g_st[0]);
                edx = MEM32(0x4B1DD0u);
            }
            eax = edi + 8 + 0x20u * ecx;
        }
        ebp += edx;
        S_POP();
        if (edx == 3)                           /* the index count: three vertices a node, or five */
            eax = ebp * 4 - 0xC;
        else
            eax = ((uint32_t)(((uint64_t)(ebp - 5) * 0xCCCCCCCDu) >> 34) * 3u) << 3;
    } else
        eax = 0;
    {                                           /* the counts; pop edi, esi, ebp, ebx; add esp, 0x48; ret 4 */
        const uint32_t list = MEM32(MEM32(E + 0x14) + 0x2C);
        hle_touch(list + 0xC, 8);
        MEM32(list + 0x10) = eax;
        MEM32(list + 0xC) = ebp;
        g_eax = eax, g_ecx = list, g_edx = list;
        g_edi = edi0, g_esi = esi0, g_ebp = ebp0, g_ebx = ebx0;
        g_flag_k = FK_ADD, g_flag_a = E + 0x10, g_flag_b = 0x48, g_flag_cf = (uint32_t)(E + 0x10 + 0x48u < E + 0x10);
        g_esp = sp + 8;
    }
    return 1;
}
#undef S_FLD
#undef S_POP

/* exe:0x424e90 (ecx this) plain ret: the particles' step update; the kernel particles_update
 * (src/game/particles.c) does the work. Spec: docs/game/hle/exe/particles.md. The shim leaves the
 * machine as the lifted code does, from what the last live node left: its frames below esp
 * (0x46b6f0's three arguments and return slot, 0x46b610's return slot over the first, 0x424b80's
 * two arguments, __ftol's return slot and frame with ebp = the nodes left in its block), [esp + 0x10]
 * its size, [0x5085dc] its draw's float, xmm0-2 its position after the move (0x46b6f0's lanes, before the height's shake), ecx its
 * colour's low 24 bits, edx the high word of the alpha's __ftol; eax 0 (the blocks' count), the
 * x87 window two deep (st6, st7 zero) when a node was live, the flags of the final add esp, 8. */
static int hle_424e90(void)
{
    const uint32_t E = g_esp;
    if (MEM32(E) != RECOMP_RETADDR)
        return 0;
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    if (__atomic_load_n(&stc.busy, __ATOMIC_ACQUIRE))   /* strip_c2: the job finished before the nodes change */
        stc_join();
    stc.posted = 0;                              /* and never taken after them */
#endif
    const uint32_t S = E - 0x18;                /* esp in the body: 8 bytes of locals, 4 registers */
    MEM32(E - 0xC) = g_ebx, MEM32(E - 0x10) = g_ebp, MEM32(E - 0x14) = g_esi, MEM32(E - 0x18) = g_edi;
    const uint32_t slots = g_ecx + 0x440u;
#ifdef SR2_GAME_HLE_CHECK
    hle_touch(slots, PARTICLE_BLOCKS * 4);
    hle_touch(0x4CDC20u, 4), hle_touch(0x5085DCu, 4);
    for (int b = 0; b < PARTICLE_BLOCKS; b++)
        if (MEM32(slots + 4u * (uint32_t)b))
            hle_touch(MEM32(slots + 4u * (uint32_t)b), PARTICLES_PER_BLOCK * (uint32_t)sizeof(strip_node));
#endif
    double alpha_scale;
    memcpy(&alpha_scale, (const void *)ADDR(0x49B4A8u), 8);
    const particle_consts k = {hle_f32(0x4953B0u), hle_f32(0x495684u), hle_f32(0x4953B0u), hle_f32(0x49B4B4u),
                               hle_f32(0x495680u), hle_f32(0x4B1E5Cu), hle_f32(0x49B4B0u), alpha_scale};
    const int race_flag = (MEM8(MEM32(0x50B108u) + 0x44) & 0x80) != 0;
    guest_u32 *rng = GUEST_W(guest_u32, 0x4CDC20u);
#if defined(SR2_FAST_INACCURACY) && !defined(SR2_GAME_HLE_CHECK)
    {   /* `fx_rng` (fast builds, 2026-12-04; particles.md « Their own generator »): the shake drawn
           from the particles' own generator, so the game's at 0x4cdc20 no longer depends on them */
        static int own = -1;
        static uint32_t fx_state = 0x1B873593u;
        if (own < 0) {
            own = hal_option("fx_rng", 1) != 0;
            if (own)
                fprintf(stderr, "[hle] exe 0x424e90: the particles draw from their own generator (fx_rng)\n");
        }
        if (own)
            rng = (guest_u32 *)&fx_state;
    }
#endif
    const particles_last L = particles_update(GUEST_W(guest_u32, slots), &k, race_flag, rng);   /* the kernel */
    if (L.any) {
        MEM32(0x5085DCu) = L.random_bits;
        hle_put_f32(E - 8, L.size);
        for (int i = 0; i < 3; i++) {           /* 0x46b6f0's results in xmm0-2, lane 0 */
            memcpy(&g_xmm[i].u32[0], &L.moved[i], 4);
            g_xmm[i].u32[1] = g_xmm[i].u32[2] = g_xmm[i].u32[3] = 0;
        }
        MEM32(S - 4) = L.colour_old;            /* 0x424b80 (size, colour), over 0x46b610's slot */
        MEM32(S - 8) = MEM32(E - 8);
        MEM32(S - 0xC) = RECOMP_RETADDR;
        MEM32(S - 0x10) = RECOMP_RETADDR;       /* __ftol's return slot and frame */
        const uint16_t cw = g_fpu_cw;
        MEM32(S - 0x14) = L.left;
        MEM16(S - 0x16) = cw;
        MEM16(S - 0x18) = (uint16_t)(cw | 0x0C00u);
        MEM64(S - 0x20) = (uint64_t)L.alpha;
        g_ecx = L.colour_low;
        g_edx = (uint32_t)((uint64_t)L.alpha >> 32);
        hle_x87_clear_from(6);                  /* 0x46b610's two pushes */
    }
    MEM32(E - 4) = 0;
    g_eax = 0;
    g_ebx = MEM32(E - 0xC), g_ebp = MEM32(E - 0x10), g_esi = MEM32(E - 0x14), g_edi = MEM32(E - 0x18);
    g_flag_k = FK_ADD, g_flag_a = E - 8, g_flag_b = 8, g_flag_cf = (uint32_t)(E < E - 8);
    g_esp = E + 4;                              /* ret */
    return 1;
}
