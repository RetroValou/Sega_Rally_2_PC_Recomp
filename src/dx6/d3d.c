/* d3d.c — Direct3D 3's rendering semantics, once (rules.md "one rendering
 * semantics"; design D11): the render states, the transforms and the
 * viewport the game set, turned into the neutral commands of src/hal
 * (clip-space vertices, a draw state, RGBA textures). The platform only
 * rasterises.
 *
 * What the game uses (the corpus, docs/game/musashi.md § Rendering):
 * - untransformed pre-lit vertices (FVF 0x1e2, D3DLVERTEX): transformed
 *   here by world x view x projection (row vectors, as Direct3D), then the
 *   viewport's clip volume mapped to its rectangle;
 * - pre-transformed vertices (FVF 0x1c4, D3DTLVERTEX): screen pixels;
 * - Direct3D's pixel centres are on integer coordinates, OpenGL's on
 *   halves: every vertex moves half a pixel (d3d_math.h: 63/128 of a pixel
 *   for pre-transformed vertices, 1/2 for the others, as measured against
 *   the oracle, question #21);
 * - table fog (FOGTABLEMODE linear) on the eye-space depth (world x view's
 *   z; 1/rhw for pre-transformed vertices), vertex fog on the specular alpha;
 * - textures from their surface's memory at its pixel format, converted to
 *   RGBA once per write (Unlock), the colour key's texels made (0,0,0,0).
 * - vertices with a normal and no colour (only arcade's start-line marshal,
 *   FVF 0x112) lit by the device: Direct3D 3's directional lights, ambient
 *   and material (diffuse part; specular is off in the game). */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "hal.h"
#include "prof.h"
#include "work.h"
#include "dx6.h"
#include "d3d_math.h"

static uint32_t rs[256];                /* render states */
static float world[16], view[16], proj[16];   /* the game's thread's copies (GetTransform, the draws' world) */
static uint32_t cur_vp, cur_tex;        /* viewport object, texture's surface */
#define MAX_HANDLES 4096
static uint32_t handle_surf[MAX_HANDLES];   /* TEXTUREHANDLE -> surface */

static void mul(const float *a, const float *b, float *r);
static uint32_t presents;
#ifdef SR2_FAST_INACCURACY
static void fz_reset(void);              /* the frozen scenery forgotten (below) */
#endif

static void identity(float *m)
{
    memset(m, 0, 16 * sizeof *m);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void once(const char *what)
{
    static const char *said[64];
    for (int i = 0; i < 64; i++) {
        if (said[i] == what)
            return;
        if (!said[i]) {
            said[i] = what;
            fprintf(stderr, "[d3d] %s\n", what);
            return;
        }
    }
}

/* Direct3D's defaults (DirectX 6 SDK), before the game sets its own */
static void defaults(void)
{
    static int done;
    if (done)
        return;
    done = 1;
    rs[3] = 1;          /* TEXTUREADDRESS wrap */
    rs[4] = 1;          /* TEXTUREPERSPECTIVE */
    rs[7] = 1;          /* ZENABLE (a Z buffer is attached) */
    rs[8] = 3;          /* FILLMODE solid */
    rs[9] = 2;          /* SHADEMODE gouraud */
    rs[14] = 1;         /* ZWRITEENABLE */
    rs[17] = rs[18] = 1;    /* TEXTUREMAG/MIN nearest */
    rs[19] = 2;         /* SRCBLEND one */
    rs[20] = 1;         /* DESTBLEND zero */
    rs[21] = 2;         /* TEXTUREMAPBLEND modulate */
    rs[22] = 3;         /* CULLMODE counter-clockwise */
    rs[23] = 4;         /* ZFUNC less or equal */
    rs[38] = 0x3f800000u;   /* FOGTABLEDENSITY 1.0 */
    identity(world);
    identity(view);
    identity(proj);
}

/* The view and projection on the render thread (2026-11-11, the run19 split: the matrices'
 * products were 23 % of d3d_draw's time on the game's thread). The game's thread sends a
 * view or projection when the game sets one (rare), in the command list's order; each draw
 * carries its world; the render thread makes world x view and that x projection with the
 * same mul, when one of them changed: the same bits as when the game's thread made them. */
typedef struct {
    uint32_t type;
    float m[16];
} mat_job;
static float r_view[16], r_proj[16];    /* the render thread's */
static uint32_t r_ver = 1;              /* bumped by each view or projection received */
static int r_init;

static void r_mat_init(void)
{
    if (!r_init)
        identity(r_view), identity(r_proj), r_init = 1;
}

static void mat_run(const void *data)
{
    const mat_job *mj = data;
    r_mat_init();
    memcpy(mj->type == 2 ? r_view : r_proj, mj->m, sizeof r_view);
    r_ver++;
}

/* `draw_far` (an enhancement, picture only; 100 %: the game's own): MGameGL's sphere tests draw
 * the scenery to draw_far % of the game's distances (src/hle/MGameGL/cull.c e30_far); what they
 * then send would stay in the fog and past the projection's far plane, both the game's. So the
 * fog's range (table fog, on the depth) and the far plane of the projection the render thread
 * uses go out by the same factor (2026-11-20, owner: the enhanced mode sees farther). The game's
 * own matrix (GetTransform) is kept. */
static float far_max = -1.0f;           /* draw_far / 100 */
static float far_cur = -1.0f;           /* the adaptive distance's factor now (far_max without it) */
static float far_k_max(void)
{
    if (far_max < 0.0f) {
        const int pct = hal_option("draw_far", SR2_ENH(100, 130));
        far_max = pct > 100 ? (float)pct / 100.0f : 1.0f;
        far_cur = far_max;
        if (far_max != 1.0f)
            fprintf(stderr, "[d3d] draw_far %d %%: the far plane at %g times the game's (the fog is the game's)\n", pct, (double)far_max);
    }
    return far_max;
}
static float far_k(void)
{
    far_k_max();
    return far_cur;
}
/* the factor the sphere tests use (src/hle/MGameGL/cull.c e30_far): the adaptive distance's */
float d3d_far_factor(void)
{
    return far_k();
}

/* The adaptive detail (owner, 2026-11-20; options draw_adapt, on in the enhanced defaults, and
 * draw_min, the floor in % of the game's for all three settings, 80 by default: it may go below
 * the game's own). A frame's work is the time from one present to the next less what is not work:
 * the frame gate's wait for the 60 Hz line (gate.c) and the bench harness's own (harness.c), both
 * added to d3d_idle_us; it includes a wait for the render thread, so a core 1 at its limit counts.
 * One pressure p in [0, 1]: up fast when a frame's work passed 15.5 ms (0.05, one more 0.05 a ms
 * past it, at most 0.2; 3 frames apart at least: owner, « avoid a big spike »), down slowly (0.05
 * after 60 frames under 13.5 ms, 15 frames apart at least). Each setting goes from its value (the
 * Enhanced options) to the floor over its own part of p, the least visible for the most geometry
 * first (owner: weighted, not linear):
 *   course_lod  p 0    - 0.5   the course's sections take their simpler models nearer
 *   draw_far    p 0.25 - 0.85  the scenery's draw distance (the deferred visibility verdicts, made
 *                              for one distance, are not used across a change: cull.c vd_same_view)
 *   lod_far     p 0.6  - 1     the cars' simpler models nearer (few, close to the eye: last)
 * Picture only (the game's state does not depend on them). Cost when on: three clock reads a
 * frame; off (Classic, draw_adapt=0): one test a frame. */
int d3d_adapt_on;                       /* read by gate.c and harness.c before they time anything */
uint32_t d3d_idle_us;
static float course_max = -1.0f, course_cur, car_max, car_cur, adapt_lo;
static void lod_init(void)
{
    if (course_max >= 0.0f)
        return;
    int c = hal_option("course_lod", SR2_ENH(100, 150)), l = hal_option("lod_far", SR2_ENH(100, 150));
    course_max = course_cur = (float)(c < 1 ? 1 : c) / 100.0f;
    car_max = car_cur = (float)(l < 1 ? 100 : l) / 100.0f;
    const int m = hal_option("draw_min", 80);
    adapt_lo = (float)(m < 50 ? 50 : m > 100 ? 100 : m) / 100.0f;
}
/* the course's switch distance's factor now (src/hle/exe/course.c course_lod_scale) */
float d3d_course_lod_k(void)
{
    lod_init();
    return course_cur;
}
/* the cars' detail distances' factor now (src/hle/exe/cardraw.c cd_lod_far) */
float d3d_car_lod_k(void)
{
    lod_init();
    return car_cur;
}
static float adapt_part(float p, float a, float b, float max)
{
    const float t = p <= a ? 0.0f : p >= b ? 1.0f : (p - a) / (b - a);
    return max <= adapt_lo ? max : max - (max - adapt_lo) * t;
}
static void far_adapt(void)
{
    static int on = -1;
    static float p;
    static unsigned since, calm;
    static uint64_t last;
    if (on < 0) {
        lod_init();
        far_k_max();
        on = hal_option("draw_adapt", SR2_ENH(0, 1)) != 0;
        if (on)
            fprintf(stderr, "[d3d] the adaptive detail: course %g, scenery %g, cars %g down to %g of the game's\n",
                    (double)course_max, (double)far_max, (double)car_max, (double)adapt_lo);
        d3d_adapt_on = on;
    }
    if (!on)
        return;
    const uint64_t now = hal_now_us();
    const uint64_t span = last ? now - last : 0, idle = d3d_idle_us;
    last = now, d3d_idle_us = 0;
    if (!span)
        return;
    const uint64_t us = span > idle ? span - idle : 0;
    since++;
    calm = us < 13500u ? calm + 1 : 0;
    if (us > 200000u)                   /* a loading frame says nothing of the view */
        return;
    float q = p;
    if (us > 15500u && since >= 3)      /* down fast: a notch, one more a ms past 15.5, at most 4 */
        q += 0.05f * (float)(1u + ((us - 15500u) / 1000u > 3u ? 3u : (us - 15500u) / 1000u));
    else if (calm >= 60 && since >= 15) /* up slowly */
        q -= 0.05f, calm = 0;
    q = q < 0.0f ? 0.0f : q > 1.0f ? 1.0f : q;
    if (q != p) {
        p = q;
        since = 0;
        course_cur = adapt_part(p, 0.0f, 0.5f, course_max);
        far_cur = adapt_part(p, 0.25f, 0.85f, far_max);
        car_cur = adapt_part(p, 0.6f, 1.0f, car_max);
        static unsigned changes;
        changes++;
        if (!(changes & (changes - 1)))
            fprintf(stderr, "[d3d] the adaptive detail: %u changes, now pressure %.2f (course %g, scenery %g, cars %g)\n",
                    changes, (double)p, (double)course_cur, (double)far_cur, (double)car_cur);
    }
}

/* The fog is the game's everywhere (owner, 2026-11-20): neither scaled with draw_far nor held
 * before the scenery's distance (a fade tried that day made the fog thicker than the game's). */
/* a perspective projection (z' = a z + b, w = c z: Direct3D's own form has c = 1) with its far plane
 * at k times, its near one kept: zn = -b / a, zf = -b / (a - c); a' = c zf' / (zf' - zn), b' = -a' zn.
 * The game makes two: the menus' (c 1, 0.1 to 1000) and the race's (c 0.906, 0.5 to 240). */
static void far_plane_out(float *m, float k)
{
    const double a = m[10], b = m[14], c = m[11];
    if (m[15] != 0.0f || !(c > 0.0) || !(a > c) || !(b < 0.0) || m[3] != 0.0f || m[7] != 0.0f) {
        static int shown;
        if (shown++ < 2)
            fprintf(stderr, "[d3d] draw_far: a projection not of the perspective form, its far plane left: "
                    "%g %g %g %g | %g %g %g %g | %g %g %g %g | %g %g %g %g\n", (double)m[0], (double)m[1], (double)m[2],
                    (double)m[3], (double)m[4], (double)m[5], (double)m[6], (double)m[7], (double)m[8], (double)m[9],
                    (double)m[10], (double)m[11], (double)m[12], (double)m[13], (double)m[14], (double)m[15]);
        return;                                 /* not that form: left as the game made it */
    }
    const double zn = -b / a, zf = -b / (a - c), zf2 = zf * (double)k;
    const double a2 = c * zf2 / (zf2 - zn);
    m[10] = (float)a2, m[14] = (float)(-a2 * zn);
    static int shown;
    if (shown++ < 4)
        fprintf(stderr, "[d3d] draw_far: a projection's far plane %g -> %g (near %g, w = %g z)\n", zf, zf2, zn, c);
}

static void mat_send(uint32_t type, const float *m)
{
    mat_job mj;
    mj.type = type;
    memcpy(mj.m, m, sizeof mj.m);
    if (type == 3 && far_k_max() != 1.0f)
        far_plane_out(mj.m, far_k_max());   /* the far plane at the most distance draw_far allows */
    hal_gfx_job(mat_run, &mj, sizeof mj);
}

/* world x view (wv) and x projection (wvp) for a draw's world, made again only when the world
 * or the view or projection changed since the last draw that made them */
static void r_products(const float *w, const float **wv_out, const float **wvp_out)
{
    static float c_world[16], c_wv[16], c_wvp[16];
    static uint32_t c_ver;
    r_mat_init();
    if (c_ver != r_ver || memcmp(c_world, w, sizeof c_world)) {
        mul(w, r_view, c_wv);
        mul(c_wv, r_proj, c_wvp);
        memcpy(c_world, w, sizeof c_world);
        c_ver = r_ver;
    }
    *wv_out = c_wv, *wvp_out = c_wvp;
}

void d3d_render_state(uint32_t state, uint32_t value)
{
    defaults();
    WORK_ADD(WK_STATE_CALLS, 1);
    if (state >= 256)
        return;
    rs[state] = value;
    if (state == 1) {                   /* TEXTUREHANDLE: the legacy way to set a texture */
        cur_tex = value && value < MAX_HANDLES ? handle_surf[value] : 0;
        if (value && !cur_tex)
            fprintf(stderr, "[d3d] TEXTUREHANDLE %u is no texture's\n", value);
    }
}

uint32_t d3d_get_render_state(uint32_t state)
{
    defaults();
    return state < 256 ? rs[state] : 0;
}

void d3d_transform(uint32_t type, const float *m)
{
    defaults();
    float *t = type == 1 ? world : type == 2 ? view : type == 3 ? proj : NULL;
    if (!t) {
        once("SetTransform of an unknown type");
        return;
    }
    memcpy(t, m, 16 * sizeof *t);
    if (t != world)
        mat_send(type, t);
    WORK_ADD(WK_STATE_CALLS, 1);
}

/* MultiplyTransform: the matrix becomes m x itself (Direct3D: the new one
 * applied first). Not called by the game in any run measured. */
void d3d_multiply_transform(uint32_t type, const float *m)
{
    defaults();
    float *t = type == 1 ? world : type == 2 ? view : type == 3 ? proj : NULL, r[16];
    if (!t) {
        once("MultiplyTransform of an unknown type");
        return;
    }
    mul(m, t, r);
    memcpy(t, r, sizeof r);
    if (t != world)
        mat_send(type, t);
}

void d3d_get_transform(uint32_t type, float *m)
{
    defaults();
    const float *t = type == 1 ? world : type == 2 ? view : type == 3 ? proj : NULL;
    if (t)
        memcpy(m, t, 16 * sizeof *m);
    else
        identity(m);
}

void d3d_viewport(uint32_t vp)
{
    cur_vp = vp;
}

#include "d3d/lighting.c"

void d3d_texture(uint32_t surface)
{
    WORK_ADD(WK_STATE_CALLS, 1);
    cur_tex = surface;
}

void d3d_texture_handle(uint32_t handle, uint32_t surface)
{
    if (handle < MAX_HANDLES)
        handle_surf[handle] = surface;
}

#ifdef SR2_FAST_INACCURACY
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#else
#include "../hle/neon_emu.h"                    /* the same lanes in plain C: the PC's traces test this path */
#endif
/* Equality tests of a frozen copy against the game's bytes, at every frozen draw on the
 * render thread (fz_raw), and of a lit draw's copy against its source (light_still, core 0):
 * 16 bytes a lane in NEON (src/hle/neon_emu.h on the PC: the same lanes). Exact: the same
 * bytes compared, equal or not. They replace newlib's memcmp, a byte loop on the Vita, two
 * calls a vertex in same_nocol: run24's `fz` was 6.77 ms a frame of core 1 in champ10_1's
 * busiest windows.
 * run49 (2026-11-13): still 20 % of core 1's busy time, ~100 MB/s. Each 64 bytes were tested
 * with four NEON-to-ARM moves (each stalls the Cortex-A9's pipeline) and the two streams were
 * read cold. Now the differences of 256 bytes are ORed in NEON and tested once, with one move
 * (fz_any: vorr then vpmax), and both streams are prefetched `fz_pf` bytes ahead (hal_option,
 * 256 by default, 0 none; a prefetch never faults, past the end either). A difference is seen
 * up to 192 bytes later than before: the answer is the same. */
static inline uint32x4_t fz_xor16(const uint8_t *a, const uint8_t *b)
{
    return veorq_u32(vld1q_u32((const uint32_t *)(const void *)a), vld1q_u32((const uint32_t *)(const void *)b));
}

static inline int fz_any(uint32x4_t d)          /* any bit set: one move to the ARM side */
{
    uint32x2_t t = vorr_u32(vget_low_u32(d), vget_high_u32(d));
    t = vpmax_u32(t, t);
    return vget_lane_u32(t, 0) != 0;
}

static int fz_pf(void)
{
    static int pf = -1;
    if (pf < 0) {
        pf = hal_option("fz_pf", 256);
        pf = pf < 0 ? 0 : pf > 4096 ? 4096 : pf & ~31;
    }
    return pf;
}

/* both streams' next block asked of the cache, a line (32 bytes on the Cortex-A9) at a time */
static inline void fz_prefetch(const uint8_t *a, const uint8_t *b, int pf)
{
    if (pf)
        for (int k = 0; k < 256; k += 32)
            __builtin_prefetch(a + pf + k), __builtin_prefetch(b + pf + k);
}

/* a and b the same over n bytes */
static int fz_equal(const uint8_t *a, const uint8_t *b, size_t n)
{
    const int pf = fz_pf();
    size_t o = 0;
    for (; o + 256 <= n; o += 256) {
        fz_prefetch(a + o, b + o, pf);
        uint32x4_t d = fz_xor16(a + o, b + o);
        for (int k = 16; k < 256; k += 16)
            d = vorrq_u32(d, fz_xor16(a + o + k, b + o + k));
        if (fz_any(d))
            return 0;
    }
    for (; o + 64 <= n; o += 64) {
        const uint32x4_t d = vorrq_u32(vorrq_u32(fz_xor16(a + o, b + o), fz_xor16(a + o + 16, b + o + 16)),
                                       vorrq_u32(fz_xor16(a + o + 32, b + o + 32), fz_xor16(a + o + 48, b + o + 48)));
        if (fz_any(d))
            return 0;
    }
    return o == n || !memcmp(a + o, b + o, n - o);
}

/* every element 0 or 2^-40 <= |x| <= 2^40 (no NaN, no infinity): each product then is 0
 * or at least 2^-80, a multiple of 2^-103, and so is every partial sum; nothing nears
 * the denormals NEON flushes to zero, and its default NaN never arises */
static int mul_neon_ok(const float *m)
{
    for (int k = 0; k < 16; k++) {
        const float x = fabsf(m[k]);
        if (x != 0.0f && !(x >= 0x1p-40f && x <= 0x1p40f))
            return 0;
    }
    return 1;
}
#endif

static void mul(const float *a, const float *b, float *r)       /* r = a x b, 4x4 row-major */
{
#ifdef SR2_FAST_INACCURACY
    /* a row of r at once: ((a0 b0 + a1 b1) + a2 b2) + a3 b3 over b's rows, each product
     * and sum one IEEE single operation as the scalar loop's (vmul, vadd: no fused
     * multiply-add), so the same bits under mul_neon_ok's guard. Two products a draw. */
    if (mul_neon_ok(a) && mul_neon_ok(b)) {
        const float32x4_t b0 = vld1q_f32(b), b1 = vld1q_f32(b + 4), b2 = vld1q_f32(b + 8), b3 = vld1q_f32(b + 12);
        for (int i = 0; i < 4; i++) {
            float32x4_t t = vmulq_n_f32(b0, a[4 * i]);
            t = vaddq_f32(t, vmulq_n_f32(b1, a[4 * i + 1]));
            t = vaddq_f32(t, vmulq_n_f32(b2, a[4 * i + 2]));
            t = vaddq_f32(t, vmulq_n_f32(b3, a[4 * i + 3]));
            vst1q_f32(r + 4 * i, t);
        }
        return;
    }
#endif
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r[4 * i + j] = a[4 * i] * b[j] + a[4 * i + 1] * b[4 + j] + a[4 * i + 2] * b[8 + j] + a[4 * i + 3] * b[12 + j];
}

uint32_t fvf_size(uint32_t fvf)
{
    uint32_t n = 0;
    switch (fvf & 0xe) {
    case 0x2: n = 12; break;            /* XYZ */
    case 0x4: n = 16; break;            /* XYZRHW */
    }
    if (fvf & 0x10) n += 12;            /* NORMAL */
    if (fvf & 0x20) n += 4;             /* RESERVED1 */
    if (fvf & 0x40) n += 4;             /* DIFFUSE */
    if (fvf & 0x80) n += 4;             /* SPECULAR */
    return n + 8 * ((fvf >> 8) & 0xf);
}

#include "d3d/surfaces.c"

#include "d3d/native_bg.c"

static void surface_written_body(uint32_t s);
void d3d_surface_written(uint32_t s)
{
    WORK_T0(t);
    surface_written_body(s);
    WORK_NS(WK_DX6_SURF_NS, t);
}

static void surface_written_body(uint32_t s)
{
    if (MEM32(s + S_CAPS) & DDSCAPS_TEXTURE) {
        MEM32(s + S_DIRTY) = 1;
        if (!MEM32(s + S_HAL))
            pending_add(s);
    } else if (is_target(s)) {
        if (hal_gfx_ready() || PROF_ABL(PROF_ABL_NOREADBACK))
            return;
        if (nbg.pending) {                      /* a .bg picture drawn natively: the lock's memory not uploaded */
            nbg.pending = 0;
            target_drawn();
            written.on = 0;
            nbg_draw();
            return;
        }
        uint32_t bpp = MEM32(s + S_BPP), pitch = MEM32(s + S_PITCH);
        uint32_t rm = MEM32(s + S_RMASK), gm = MEM32(s + S_RMASK + 4), bm = MEM32(s + S_RMASK + 8);
        const uint8_t *mem = (const uint8_t *)hle_ptr(MEM32(s + S_MEM));
        size_t n = (size_t)pitch * HAL_GFX_H;
        target_drawn();
        if (written.on && written.w == HAL_GFX_W && written.h == HAL_GFX_H && written.pitch == pitch &&
            written.bpp == bpp && written.rm == rm && written.gm == gm && written.bm == bm && written.n == n &&
            !memcmp(written.mem, mem, n)) {
            once("an Unlock of the target as last written: the last upload drawn again");
            PROF_BEGIN(t_write);
            hal_gfx_write(NULL);
            PROF_END(PROF_B_WRITE, t_write);
            return;
        }
        if (written.n != n) {
            free(written.mem);
            written.mem = malloc(n);
            written.n = written.mem ? n : 0;
        }
        written.on = written.mem != NULL;
        if (written.on) {
            memcpy(written.mem, mem, n);
            written.w = HAL_GFX_W, written.h = HAL_GFX_H, written.pitch = pitch, written.bpp = bpp;
            written.rm = rm, written.gm = gm, written.bm = bm;
        }
        /* converted and uploaded by the render thread (write_job): here only
         * the copy of the rows into the command list */
        PROF_BEGIN(t_write);
        write_hdr *j = (write_hdr *)hal_gfx_job_space(write_job, sizeof *j + n);
        j->w = HAL_GFX_W, j->h = HAL_GFX_H, j->pitch = pitch, j->bpp = bpp, j->rm = rm, j->gm = gm, j->bm = bm;
        memcpy(j + 1, mem, n);
        hal_gfx_job_done();
        PROF_END(PROF_B_WRITE, t_write);
    } else if (!(MEM32(s + S_CAPS) & DDSCAPS_PRIMARYSURFACE))
        once("a surface written that is neither a texture nor the render target: not drawn");
}

void d3d_surface_gone(uint32_t s)
{
    pending_drop(s);
#ifdef SR2_FAST_INACCURACY
    if (MEM32(s + S_HAL))
        fz_reset();                             /* a texture released: the same */
#endif
    if (MEM32(s + S_HAL))
        hal_gfx_texture_free((int)MEM32(s + S_HAL));
    MEM32(s + S_HAL) = 0;
    if (cur_tex == s)
        cur_tex = 0;
    for (int i = 0; i < MAX_HANDLES; i++)
        if (handle_surf[i] == s)
            handle_surf[i] = 0;
}

/* ---- drawing ---- */
static float fbits(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

static void viewport_of(float *vx, float *vy, float *vw, float *vh, float *clip, float *minz, float *maxz)
{
    if (cur_vp) {
        *vx = (float)MEM32(cur_vp + V_X);
        *vy = (float)MEM32(cur_vp + V_Y);
        *vw = (float)MEM32(cur_vp + V_W);
        *vh = (float)MEM32(cur_vp + V_H);
        for (int i = 0; i < 4; i++)
            clip[i] = fbits(MEM32(cur_vp + V_CLIP + 4u * (uint32_t)i));
        *minz = fbits(MEM32(cur_vp + V_MINZ));
        *maxz = fbits(MEM32(cur_vp + V_MAXZ));
    } else {
        *vx = *vy = 0;
        *vw = HAL_GFX_W;
        *vh = HAL_GFX_H;
        clip[0] = -1, clip[1] = 1, clip[2] = 2, clip[3] = 2;
        *minz = 0, *maxz = 1;
    }
    if (clip[2] == 0)
        clip[2] = 2;
    if (clip[3] == 0)
        clip[3] = 2;
}

static void draw_state(hal_draw_state *s, int pretransformed, float vx, float vy, float vw, float vh, float minz, float maxz)
{
    memset(s, 0, sizeof *s);
    uint32_t t = cur_tex;
    if (t && (MEM32(t + S_DIRTY) || !MEM32(t + S_HAL)))
        upload(t);
    s->texture = t ? (int)MEM32(t + S_HAL) : 0;
    s->tex_linear_mag = rs[17] >= 2;
    s->tex_linear_min = rs[18] == 2 || rs[18] == 4 || rs[18] == 6;     /* LINEAR, MIPLINEAR, LINEARMIPLINEAR */
    s->tex_wrap = rs[3] != 3;
    if (rs[3] == 2)
        once("TEXTUREADDRESS mirror drawn as wrap");
    s->tex_blend = (uint8_t)rs[21];
    s->colorkey = rs[41] && t && MEM32(t + S_CK);
    s->blend = rs[27] != 0;
    s->src_blend = (uint8_t)rs[19];
    s->dst_blend = (uint8_t)rs[20];
    s->z_test = rs[7] != 0;
    s->z_write = rs[14] != 0;
    s->z_func = (uint8_t)rs[23];
    s->cull = rs[22] == 2 ? 1 : rs[22] == 3 ? 2 : 0;
    s->specular = rs[29] != 0;
    s->flat = rs[9] == 1;
    if (s->flat)
        once("SHADEMODE flat drawn as gouraud");
    if (rs[28]) {
        s->fog = rs[35] ? HAL_FOG_LINEAR : HAL_FOG_VERTEX;
        if (rs[35] == 1 || rs[35] == 2)
            once("exponential table fog drawn as linear");
        s->fog_color = rs[34];
        s->fog_start = fbits(rs[36]);
        s->fog_end = fbits(rs[37]);
        if (s->fog_end == s->fog_start)
            s->fog_end = s->fog_start + 1;
    }
    s->vp_x = (int)vx;
    s->vp_y = (int)vy;
    s->vp_w = (int)vw;
    s->vp_h = (int)vh;
    s->z_min = pretransformed ? 0.0f : minz;
    s->z_max = pretransformed ? 1.0f : maxz;
}

/* the part of hal_draw_state the game's thread decides: up to the transform's fields */
#define DS_CORE offsetof(hal_draw_state, xform)

/* A draw, recorded: what the transform reads, copied at the call (the game
 * may change its vertices and states right after), then the raw vertices
 * and the indices. The transform itself (draw_run) is a hal_gfx_job: on the
 * render thread when the platform has one (study/vita-optimisation.md C1),
 * the same arithmetic in the same order either way. */
typedef struct {
    uint32_t prim, fvf, nv, ni, stride, pos, has_idx, tw, th;
    uint32_t hdr;                       /* this header's bytes in the job: the vertices follow */
    uint32_t light;                     /* d3d_defer_light's generation to light the vertices with, or 0 */
    uint32_t fz_id, fz_mode;            /* the frozen scenery (below): 1 keep these vertices as fz_id, 2 draw fz_id's,
                                           4 the same with new colours (8 bytes a vertex follow the header),
                                           5 the same with a fade's parameters (the colours made there) */
    uint32_t fz_fade;                   /* a mesh exe 0x4810b0 recolours: its colours left out of the comparison */
    uint32_t fd_from, fd_to;            /* fz_mode 5: the fade's colour sets (guest), its t: the colours made in the copy */
    float fd_t;
    uint32_t fd_apply;                  /* a lit draw not frozen: the fade made in its own copy, before the lighting */
    uint32_t fz_epoch;                  /* the stage the id belongs to (fz_reset) */
    uint32_t fz_v, fz_i;                /* their guest addresses, for the render thread's comparison */
#ifdef SR2_FREEZE_AUDIT
    uint32_t fz_pg;                     /* the audit: the pages' generations at the draw (freeze.c fz_pages) */
    uint32_t fz_dbg, fz_verts, fz_vfrom; /* the audit: light at the decision, the draw's vertices, where they were read */
#endif
    d3d_vgen gen;                       /* d3d_draw_gen: the vertices made here from the job's payload (nv x stride) */
    float vx, vy, vw, vh, clip[4];
    float world[16];                    /* world x view x projection: made where the draw runs (r_products) */
    uint8_t s_core[DS_CORE];            /* the draw state up to its transform's fields, which the render
                                           thread fills (draw_state_of): ~100 bytes a draw not copied */
    lightset lights;                    /* last: only its used lights are copied (~1.5 KB a draw were) */
} draw_job;

/* the draw's state on the render thread: its recorded part, the transform's fields zero */
static void draw_state_of(const draw_job *j, hal_draw_state *st)
{
    memset(st, 0, sizeof *st);
    memcpy(st, j->s_core, DS_CORE);
}

#ifdef SR2_FAST_INACCURACY
/* The positions left to the vertex shader (core 1 shows
 * in the frame now; « visually identical » allowed): the same arithmetic as
 * d3d_viewport_clip after the world x view x projection product, folded into
 * one matrix per draw, or d3d_tl_clip's scale and offset; the GPU's float
 * rounding instead of the CPU's, so pictures may differ in their last bits.
 * The vertices keep only their fields: no product, no division per vertex. */
static void shader_xform(const draw_job *j, const float *wv, const float *wvp, hal_draw_state *s)
{
    if (j->pos == 0x4) {
        float W = (float)j->tw, H = (float)j->th;
        s->xform = 2;
        s->xtl[0] = 2.0f / W, s->xtl[1] = (D3D_TL_CENTRE - W) / W;
        s->xtl[2] = 2.0f / -H, s->xtl[3] = (D3D_TL_CENTRE - H) / -H;
        return;
    }
    float sx = 2.0f / (float)j->tw, sy = 2.0f / (float)j->th, px = j->vx + D3D_HALF, py = j->vy + D3D_HALF;
    float a = j->vw * sx / j->clip[2], b = (px * sx - 1.0f) - j->clip[0] * a;
    float d = j->vh * sy / j->clip[3], e = (1.0f - py * sy) - j->clip[1] * d;
    s->xform = 1;
    for (int i = 0; i < 4; i++) {
        const float *m = wvp + 4 * i;
        s->xr[i][0] = m[0] * a + m[3] * b;
        s->xr[i][1] = m[1] * d + m[3] * e;
        s->xr[i][2] = 2.0f * m[2] - m[3];
        s->xr[i][3] = m[3];
        s->xfog[i] = wv[4 * i + 2];
    }
}
#endif

#include "d3d/defer_light.c"

#ifdef SR2_FAST_INACCURACY
/* the fast builds' vertices are their fields copied (the shader transforms):
 * one loop per vertex format, its tests and sizes constants, no call; 0 when a
 * position is not a number or infinite (q - q is a NaN only then: a sum, no
 * branch), a draw the GPUs would make differently (screen-wide triangles on the
 * Vita's), so not drawn */
/* In the same pass (2026-11-20, « piste 3 »: the source read once, while in the cache): with nrm,
 * the normal at +0xc after each vertex (hal_lit_vertex, a draw lit by the GPU); with uv_in, whether
 * every texture coordinate lies within [0, 1] (uv_inside's verdict, NaN outside). */
static inline __attribute__((always_inline)) int copy_fields(hal_vertex *o, size_t ostride, const uint8_t *p, uint32_t nv,
                                                              uint32_t stride, int rhw, int diff, int spec, int tex,
                                                              uint32_t od, uint32_t os, uint32_t ot, int nrm, int *uv_in)
{
    float bad = 0;
    const float lo = -1.0f / 1024.0f, hi = 1.0f + 1.0f / 1024.0f;
    int inside = 1;
    for (uint32_t i = 0; i < nv; i++, p += stride, o = (hal_vertex *)(void *)((uint8_t *)o + ostride)) {
        float q[4];
        memcpy(q, p, rhw ? 16 : 12);
        o->x = q[0], o->y = q[1], o->z = q[2], o->w = rhw ? q[3] : 1.0f;
        bad += (q[0] - q[0]) + (q[1] - q[1]) + (q[2] - q[2]) + (rhw ? q[3] - q[3] : 0.0f);
        if (diff)
            memcpy(&o->diffuse, p + od, 4);
        else
            o->diffuse = 0xffffffffu;
        if (spec)
            memcpy(&o->specular, p + os, 4);
        else
            o->specular = 0;
        if (tex) {
            float uv[2];
            memcpy(uv, p + ot, 8);
            memcpy(&o->u, uv, 8);
            if (uv_in)
                inside &= uv[0] >= lo && uv[0] <= hi && uv[1] >= lo && uv[1] <= hi;
        } else
            o->u = o->v = 0;
        if (nrm)
            memcpy(((hal_lit_vertex *)(void *)o)->n, p + 0xc, 12);
    }
    if (uv_in)
        *uv_in = tex ? inside : 0;
    return bad == 0;
}

/* `uv_clamp` (hal_option, 1 by default): a draw whose
 * texture coordinates all lie within [0, 1] samples its texture clamped to
 * the edge instead of wrapped (Direct3D's default address mode, which the
 * game leaves on). Drawn larger than the game's 640x480 (the Vita's sizes),
 * bilinear filtering at such a quad's border mixed in the texels of its
 * opposite side: a line at the seams of the menus' tiled pictures and on the
 * borders of the scenery's sprites. At 640x480 the samples fall on texel
 * centres and both modes give the same picture. Picture only. */
static int uv_clamp_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("uv_clamp", 1) != 0;
    return on;
}

static int uv_inside(const uint8_t *p, uint32_t nv, uint32_t stride)
{
    const float lo = -1.0f / 1024.0f, hi = 1.0f + 1.0f / 1024.0f;
    for (uint32_t i = 0; i < nv; i++, p += stride) {
        float uv[2];
        memcpy(uv, p, sizeof uv);
        if (!(uv[0] >= lo && uv[0] <= hi && uv[1] >= lo && uv[1] <= hi))     /* NaN: outside */
            return 0;
    }
    return 1;
}

#define COPY_CASE(k) \
    case k: return copy_fields(o, ostride, p, nv, stride, (k) & 8, (k) & 4, (k) & 2, (k) & 1, od, os, ot, nrm, uv_in)
/* ostride: sizeof(hal_vertex), or sizeof(hal_lit_vertex) for a draw lit by the GPU (nrm: its normals
 * copied in the same pass); uv_in: NULL, or the texture coordinates' verdict (copy_fields) */
static int copy_all(hal_vertex *o, size_t ostride, const uint8_t *p, uint32_t nv, uint32_t stride, uint32_t fvf,
                     uint32_t pos, uint32_t od, uint32_t os, uint32_t ot, int nrm, int *uv_in)
{
    switch ((pos == 0x4) << 3 | !!(fvf & 0x40) << 2 | !!(fvf & 0x80) << 1 | !!((fvf >> 8) & 0xf)) {
        COPY_CASE(0); COPY_CASE(1); COPY_CASE(2); COPY_CASE(3); COPY_CASE(4); COPY_CASE(5); COPY_CASE(6); COPY_CASE(7);
        COPY_CASE(8); COPY_CASE(9); COPY_CASE(10); COPY_CASE(11); COPY_CASE(12); COPY_CASE(13); COPY_CASE(14); COPY_CASE(15);
    }
    return 1;
}
#undef COPY_CASE
#endif

#include "d3d/freeze.c"

static void draw_run(const void *data)
{
    static hal_vertex vbuf[65536 * 4 / 3 + 1];  /* 65 536 vertices, or as many lit ones (48 bytes each) */
    const draw_job *j = data;
    const uint8_t *raw = (const uint8_t *)j + j->hdr;
#ifdef SR2_PROF
    static unsigned sample;                     /* this draw's laps timed (prof.h PROF_SBEGIN) */
    const int sampled = ++sample % PROF_SAMPLE == 0;
#endif
#ifdef SR2_FAST_INACCURACY
    if (j->gen) {                               /* d3d_draw_gen: the vertices (and indices) made from the payload, on this thread */
        static uint8_t gen_buf[65536 * 32 + 3 * 65536 * 2];
        if ((size_t)j->nv * j->stride + (size_t)j->ni * 2 > sizeof gen_buf)
            return;
        PROF_SBEGIN(t_gen, sampled);
        j->gen(raw, gen_buf, j->nv);
        PROF_SEND(PROF_B_GEN, t_gen, sampled);
        raw = gen_buf;
    }
    if (j->fd_apply) {                          /* a handed-over fade (a lit draw's source): made in this copy first */
        PROF_SBEGIN(t_fade, sampled);
        mesh_color_fade((mesh_vertex *)(void *)(uintptr_t)raw, GUEST(mesh_vertex, j->fd_from), GUEST(mesh_vertex, j->fd_to), j->nv,
                        j->fd_t);
        PROF_SEND(PROF_B_FADE, t_fade, sampled);
    }
    if (j->fz_mode) {
        PROF_SBEGIN(t_fz, sampled);
        raw = fz_raw(j, raw);
        PROF_SEND(PROF_B_FZ, t_fz, sampled);
        if (!raw)
            return;
    }
#endif
    const uint16_t *idx = j->has_idx ? (const uint16_t *)(raw + (size_t)j->nv * j->stride) : NULL;
    uint32_t fvf = j->fvf, pos = j->pos;
#ifdef SR2_FAST_INACCURACY
    /* `light_shader` (hal_option; the lighting as a shader,
     * to improve the picture a little): 1 the GPU lights each vertex (the
     * default since 2026-11-11: the owner found 2 bound the Vita's GPU), 2 the
     * point lights per pixel; 0 the CPU here, as the game's arithmetic */
    static int gpu_light = -1;
    static hal_light glight;
    if (gpu_light < 0) {
        gpu_light = hal_option("light_shader", 1);
        if (gpu_light < 0 || gpu_light > 2)
            gpu_light = 0;
    }
    /* the snapshot as the GPU's light made once per generation (2026-11-20, « piste 1 »: it was
     * made again for each draw, and its arrays compared again by the GL backend); its stamp tells
     * the backend when to send the uniforms again */
    static uint32_t glight_gen;
    static int glight_ok;
    if (gpu_light && j->light && j->light == lcur.gen && glight_gen != lcur.gen && lcur.to_gpu) {
        glight_gen = lcur.gen;
        glight_ok = lcur.to_gpu(lcur.snap, &glight);
        static uint32_t stamps;
        glight.stamp = ++stamps ? stamps : ++stamps;
    }
    const int on_gpu = gpu_light && j->light && j->light == lcur.gen && pos == 0x2 && j->stride == 32 &&
                       (fvf & 0x40) && lcur.to_gpu && glight_gen == lcur.gen && glight_ok;
    if (j->light && j->light == lcur.gen && !on_gpu) {
#else
    if (j->light && j->light == lcur.gen) {     /* the deferred lighting, in this copy (d3d_defer_light) */
#endif
        PROF_BEGIN(t_light);
#ifdef SR2_FAST_INACCURACY
        if (raw != (const uint8_t *)j + j->hdr) {   /* a frozen copy (freeze_lit): lit in a copy of it */
            static uint8_t lit_buf[65536 * 32 + 2 * 65536 * 3];
            const size_t vb = (size_t)j->nv * 32, ib = j->has_idx ? (size_t)j->ni * 2 : 0;
            if (vb + ib > sizeof lit_buf)
                return;
            memcpy(lit_buf, raw, vb + ib);
            raw = lit_buf;
            idx = j->has_idx ? (const uint16_t *)(raw + vb) : NULL;
        }
#endif
        uint8_t *w = (uint8_t *)(uintptr_t)raw;
        for (uint32_t i = 0; i < j->nv; i++)
            lcur.fn(lcur.snap, w + (size_t)i * 32);
        PROF_END(PROF_B_LIGHT, t_light);
    }
    const float *wv = NULL, *wvp = NULL;
    if (pos == 0x2) {
        PROF_SBEGIN(t_prod, sampled);
        r_products(j->world, &wv, &wvp);
        PROF_SEND(PROF_B_PROD, t_prod, sampled);
    }
    PROF_BEGIN(t_xform);
    uint32_t off_diff = (pos == 0x2 ? 12 : 16) + (fvf & 0x10 ? 12 : 0) + (fvf & 0x20 ? 4 : 0);
    uint32_t off_spec = off_diff + (fvf & 0x40 ? 4 : 0), off_tex = off_spec + (fvf & 0x80 ? 4 : 0);
    /* the platform's vertex memory when it gives one (the fast builds: the batch's
     * own, not copied again), else ours */
#ifdef SR2_FAST_INACCURACY
    /* with the GPU's lighting, each vertex with its normal (the unlit copy's
     * +0xc) after it: hal_lit_vertex, 48 bytes, as much memory as 4/3 vertices */
    const size_t ostride = on_gpu ? sizeof(hal_lit_vertex) : sizeof(hal_vertex);
    const int extra = on_gpu ? (int)(((size_t)j->nv * (sizeof(hal_lit_vertex) - sizeof(hal_vertex)) + sizeof(hal_vertex) - 1) /
                                     sizeof(hal_vertex)) : 0;
    /* a frozen draw whose copy is unchanged (fz_mode 2), not lit on the CPU and drawn by
     * copy_all: its vertices converted once and kept (fz_conv_get), the same bytes as copy_all
     * makes from that copy (the key: the layout; the copy replaced drops them, recoloured makes
     * them stale). A draw newly frozen (fz_mode 1) keeps its conversion too, when its copy was
     * kept (2026-11-13, core 1 at the models' appearance): its job's vertices are the bytes
     * fz_raw just copied (no fade made in them: fd_apply, nor made by gen), so the conversion is
     * the one fz_mode 2 would make from that copy at the next draw, made once instead of twice. */
    const int kept1 = j->fz_mode == 1 && fz_store[j->fz_id].raw && fz_store[j->fz_id].vb == j->nv * j->stride &&
                      fz_store[j->fz_id].ib == j->ni * 2;
    const int cacheable = (j->fz_mode == 2 || kept1) && !j->gen && !j->fd_apply && (!j->light || on_gpu) &&
                          (!(fvf & 0x10) || (fvf & 0x40));
    const uint32_t ckey = fvf | (uint32_t)j->stride << 16 | (uint32_t)pos << 24 | (uint32_t)on_gpu << 31;
    const uint32_t cbytes = j->nv * (uint32_t)ostride;
    int uv_in = -1;
    const hal_vertex *cv = cacheable ? fz_conv_get(j->fz_id, ckey, cbytes, &uv_in) : NULL;
    hal_vertex *v = cv ? NULL : hal_gfx_vertex_space((int)j->nv + extra);
    if (!v && !cv)
        v = vbuf;
    hal_draw_state st;
    draw_state_of(j, &st);
    shader_xform(j, wv, wvp, &st);
    /* a wrapped texture whose coordinates all lie within [0, 1]: clamped (uv_clamp_on). The verdict
     * is the kept one (cv), else made in copy_all's pass below (« piste 3 »), else read apart */
    const int uv_ask = st.tex_wrap && st.texture > 0 && ((fvf >> 8) & 0xf) && uv_clamp_on();
    const int by_copy = !cv && (!(fvf & 0x10) || (fvf & 0x40));
    if (uv_ask && !by_copy) {
        if (uv_in < 0)
            uv_in = uv_inside(raw + off_tex, j->nv, j->stride);
        if (uv_in)
            st.tex_wrap = 0;
    }
    if (on_gpu) {                               /* the normals: copied in copy_all's pass */
        glight.mode = (uint8_t)gpu_light;
        st.light = &glight;
        once("vertex lighting by the GPU (light_shader)");
    }
    if (cv) {                                   /* converted before: drawn as kept */
        WORK_R_ADD(WR_CONV_KEPT_VERTS, j->nv);
        PROF_END(PROF_B_XFORM, t_xform);
        PROF_DRAW(&st, (int)j->prim, cv, (int)j->nv, idx, (int)j->ni);
        sr2_draw_src = 1u | 4u | (j->light ? 8u : 0u) | (on_gpu ? 16u : 0u);
        PROF_BEGIN(t_cdraw);
        hal_gfx_draw(&st, (int)j->prim, cv, (int)j->nv, idx, (int)j->ni);
        PROF_END(PROF_B_DRAW, t_cdraw);
        return;
    }
#else
    hal_vertex *v = hal_gfx_vertex_space((int)j->nv);
    if (!v)
        v = vbuf;
#endif
#ifdef SR2_FAST_INACCURACY
    const hal_draw_state *ds = &st;
    WORK_R_ADD(WR_CONV_VERTS, j->nv);
    if (!(fvf & 0x10) || (fvf & 0x40)) {        /* not lit by the device: the fields alone */
        int uv_copy = 0;
        if (!copy_all(v, ostride, raw, j->nv, j->stride, fvf, pos, off_diff, off_spec, off_tex, on_gpu,
                      uv_ask || cacheable ? &uv_copy : NULL)) {
            once("a draw with a position not a number or infinite: not drawn");
            PROF_END(PROF_B_XFORM, t_xform);
            return;
        }
        if (uv_ask && uv_copy)
            st.tex_wrap = 0;
        if (cacheable)                          /* the verdict kept too (texture coordinates only) */
            fz_conv_put(j->fz_id, ckey, v, cbytes, uv_copy);
        goto drawn;
    }
#else
    hal_draw_state st;
    draw_state_of(j, &st);
    const hal_draw_state *ds = &st;
#endif
    for (uint32_t i = 0; i < j->nv; i++) {
        const uint8_t *p = raw + (size_t)i * j->stride;
        float in[4];
        memcpy(in, p, (pos == 0x2 ? 3 : 4) * sizeof(float));
        hal_vertex *o = &v[i];
#ifdef SR2_FAST_INACCURACY
        o->x = in[0], o->y = in[1], o->z = in[2], o->w = pos == 0x2 ? 1.0f : in[3];   /* the fog: the shader's */
#else
        if (pos == 0x4) {                               /* screen pixels and 1/w */
            float g[4];
            d3d_tl_clip(in, j->tw, j->th, g);
            o->x = g[0], o->y = g[1], o->z = g[2], o->w = g[3];
            o->fog = o->w;                              /* table fog: the eye distance, 1/rhw */
        } else {
            float c[4];
            for (int k = 0; k < 4; k++)
                c[k] = in[0] * wvp[k] + in[1] * wvp[4 + k] + in[2] * wvp[8 + k] + wvp[12 + k];
            float g[4];
            d3d_viewport_clip(c, j->vx, j->vy, j->vw, j->vh, j->clip, j->tw, j->th, g);
            o->x = g[0], o->y = g[1], o->z = g[2], o->w = g[3];
            /* table fog on the eye-space depth, as wined3d: w is that depth
             * only when the projection's _34 is 1 (the game's is 0.906 in a race) */
            o->fog = in[0] * wv[2] + in[1] * wv[6] + in[2] * wv[10] + wv[14];
        }
#endif
        if (fvf & 0x40)
            memcpy(&o->diffuse, p + off_diff, 4);
        else if (fvf & 0x10) {                          /* lit by the device */
            float nrm[3];
            memcpy(nrm, p + (pos == 0x2 ? 12 : 16), sizeof nrm);
            o->diffuse = lit(nrm, j->world, &j->lights);
        } else
            o->diffuse = 0xffffffffu;
        if (fvf & 0x80)
            memcpy(&o->specular, p + off_spec, 4);
        else
            o->specular = 0;
        if ((fvf >> 8) & 0xf) {
            memcpy(&o->u, p + off_tex, sizeof(float));
            memcpy(&o->v, p + off_tex + 4, sizeof(float));
        } else
            o->u = o->v = 0;
    }
#ifdef SR2_FAST_INACCURACY
drawn:
#endif
    PROF_END(PROF_B_XFORM, t_xform);
    PROF_DRAW(ds, (int)j->prim, v, (int)j->nv, idx, (int)j->ni);
#ifdef SR2_FAST_INACCURACY
    sr2_draw_src = (j->gen ? 2u : 0u) | (j->fz_mode ? 4u : 0u) | (j->light ? 8u : 0u) | (on_gpu ? 16u : 0u) | (j->fd_apply ? 32u : 0u);
#endif
    PROF_BEGIN(t_draw);
    hal_gfx_draw(ds, (int)j->prim, v, (int)j->nv, idx, (int)j->ni);
    PROF_END(PROF_B_DRAW, t_draw);
}

#include "d3d/vstat.c"

static void draw_body(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni)
{
    static draw_job hdr;                        /* filled first: draw_state may make a job of its own */
    defaults();
    if (!nv || nv > 65536 || !verts || hal_gfx_ready())
        return;
    WORK_T0S(tw);                               /* the split of WK_DX6_DRAW_NS, sampled with it (work.h) */
#ifdef SR2_PROF
    static unsigned prof_n;                     /* rec and vcopy timed on one draw in PROF_SAMPLE (prof.h) */
    const int ps = ++prof_n % PROF_SAMPLE == 0;
#endif
    PROF_SBEGIN(t_rec, ps);
    WORK_ADD(WK_DRAWS, 1);
    WORK_ADD(WK_DRAW_VERTS, nv);
    uint32_t pos = fvf & 0xe, stride = fvf_size(fvf);
    if (pos != 0x2 && pos != 0x4) {
        once("a vertex format without XYZ or XYZRHW: not drawn");
        PROF_SEND(PROF_B_REC, t_rec, ps);
        return;
    }
    if ((fvf & 0x10) && (fvf & 0x40))
        once("vertices with a normal and a colour: the colour used, not lit");
    size_t vbytes = (size_t)nv * stride, ibytes = idx ? (size_t)ni * 2 : 0;
    draw_job *j = &hdr;
    j->prim = prim, j->fvf = fvf, j->nv = nv, j->ni = idx ? ni : 0, j->stride = stride, j->pos = pos;
    j->has_idx = idx != 0, j->tw = HAL_GFX_W, j->th = HAL_GFX_H;
    j->gen = NULL;
    j->light = light_of(verts, vbytes, stride);
    const uint32_t vfrom = lit_read_from(verts, vbytes, j->light);   /* lit_direct: the source, else verts */
    WORK_LAP(WK_D_LITOF_NS, tw);
    PHASE(WK_PH_D_REC);
    float minz, maxz;
    viewport_of(&j->vx, &j->vy, &j->vw, &j->vh, j->clip, &minz, &maxz);
    memcpy(j->world, world, sizeof world);
    if ((fvf & 0x10) && !(fvf & 0x40))
        lights_now(&j->lights);
    else
        j->lights.n = 0;
    PROF_SEND(PROF_B_REC, t_rec, ps);
    WORK_LAP(WK_D_REC_NS, tw);
    PHASE(WK_PH_D_STATE);
#ifdef SR2_WORK
    {
        static uint32_t last_tex;
        if (cur_tex != last_tex)
            WORK_ADD(WK_TEX_CHANGES, 1), last_tex = cur_tex;
    }
#endif
    {
        hal_draw_state ds_;
        draw_state(&ds_, pos == 0x4, j->vx, j->vy, j->vw, j->vh, minz, maxz);   /* uploads the texture if it changed */
        memcpy(j->s_core, &ds_, DS_CORE);
    }
    WORK_LAP(WK_D_STATE_NS, tw);
    PHASE(WK_PH_D_FZ);
    /* the header up to its last used light, then the vertices and indices
     * straight from guest memory into the job (one copy: no staging buffer
     * between them and the command list) */
    PROF_SBEGIN(t_vcopy, ps);
    const size_t head = offsetof(draw_job, lights) + offsetof(lightset, l) + (size_t)j->lights.n * sizeof j->lights.l[0];
    j->hdr = (uint32_t)head;
#ifdef SR2_FAST_INACCURACY
    fz_decide(j, verts, (uint32_t)vbytes, idx, (uint32_t)ibytes);   /* sets fz_v: the key's vertices */
    WORK_LAP(WK_D_FZ_NS, tw);
    PHASE(WK_PH_D_FADE);
    j->fz_i = idx, j->fz_epoch = fz_epoch;
#ifdef SR2_FREEZE_AUDIT
    j->fz_dbg = (j->light != 0) | (dl.on && verts >= dl.lo && verts < dl.hi) << 1, j->fz_verts = verts, j->fz_vfrom = vfrom;
#endif
    j->fd_apply = 0;
    const int in_dl = dl.on && verts >= dl.lo && verts + vbytes <= dl.hi && !((verts - dl.lo) & 31);
    if (fd_n && j->stride == 32 && in_dl) {    /* MGameGL's lit path's output: a copy of its source, which may carry
                                                  a handed-over fade (the colours, or the lighting's +0x10/+0x14) */
        const uint32_t src = dl.src + (verts - dl.lo);
        fd_ent *fd = fd_cover(src, (uint32_t)vbytes);
        if (fd) {
            const uint32_t off = src - fd->v;
            j->fd_from = fd->from + off, j->fd_to = fd->to + off, j->fd_t = fd->t;
            if (j->fz_mode == 4 && j->light)   /* frozen: the colours made in the frozen copy */
                j->fz_mode = 5;
            else if (j->fz_mode != 2 || !j->light)   /* copied: made in the job's copy, before any lighting */
                j->fd_apply = 1, j->fz_mode = j->fz_mode == 2 || j->fz_mode == 4 ? 0 : j->fz_mode;
        } else if (fd_n) {                     /* a fade over part of it only: made in the source, the output copied again */
            const uint32_t before = fd_stat.flushed;
            d3d_fade_flush_why(src, src + (uint32_t)vbytes, 2);
            if (fd_stat.flushed != before && vfrom == verts)   /* lit_direct: the draw reads the source itself */
                memcpy(hle_ptr(verts), hle_ptr(src), vbytes);
        }
    } else if (fd_n && j->stride == 32) {      /* a pre-lit mesh whose fade was handed over (d3d_fade_defer) */
        if (dl.on && verts < dl.hi && verts + vbytes > dl.lo) {   /* straddling the lit path's output: its source made, copied again */
            const uint32_t lo = verts > dl.lo ? verts : dl.lo, hi = verts + (uint32_t)vbytes < dl.hi ? verts + (uint32_t)vbytes : dl.hi;
            const uint32_t before = fd_stat.flushed;
            d3d_fade_flush_why(dl.src + (lo - dl.lo), dl.src + (hi - dl.lo), 2);
            if (fd_stat.flushed != before)
                memcpy(hle_ptr(lo), hle_ptr(dl.src + (lo - dl.lo)), hi - lo);
        }
        fd_ent *fd = fd_find(verts);
        const int whole = fd && vbytes <= (size_t)fd->n * 32;
        if (whole && j->fz_mode == 4)          /* frozen, its colours to make: its parameters sent instead */
            j->fz_mode = 5, j->fd_from = fd->from, j->fd_to = fd->to, j->fd_t = fd->t;
        else if (!(whole && j->fz_mode == 2))  /* anything else reads the guest's colours: made now */
            d3d_fade_flush_why(verts, verts + (uint32_t)vbytes, j->fz_mode == 0 ? 0 : j->fz_mode == 1 ? 1 : 2);
    }
    WORK_LAP(WK_D_FADE_NS, tw);
    PHASE(WK_PH_D_COPY);
#ifdef SR2_HOTPROBE
    {
        void sr2hp_draw_note(int kind, uint32_t nv);   /* platform/common/hotprobe.c: draws by function (study) */
        sr2hp_draw_note(j->fz_mode == 2 || j->fz_mode == 4 || j->fz_mode == 5, nv);
    }
#endif
#ifdef SR2_WSET
    {
        extern uint32_t sr2_wset_draws, sr2_wset_frozen;   /* platform/linux/wset.c */
        sr2_wset_draws++;
        if (j->fz_mode == 2 && !j->light)
            sr2_wset_frozen++;
    }
#endif
    if (j->fz_mode == 5) {                      /* frozen, the fade made where it is drawn: the header alone */
        uint8_t *fb = (uint8_t *)hal_gfx_job_space(draw_run, head);
        memcpy(fb, j, head);
        PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
        WORK_LAP(WK_D_COPY_NS, tw);
        PHASE(WK_PH_D_LSTILL);
        hal_gfx_job_done();
        WORK_ADD(WK_DRAW_FROZEN, 1);
        fz_stat.frozen_b += vbytes + ibytes;
        fd_stat.sent++;
        target_drawn();
        return;
    }
    if (j->fz_mode == 3) {                      /* SR2_FZ_HIDE: not drawn */
        PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
        return;
    }
    if (j->fz_mode == 4) {                      /* frozen, with a fade's new colours */
        uint8_t *fb = (uint8_t *)hal_gfx_job_space(draw_run, head + (size_t)nv * 8);
        memcpy(fb, j, head);
        const uint8_t *g = (const uint8_t *)hle_ptr(j->fz_v);
        for (uint32_t k = 0; k < nv; k++)
            memcpy(fb + head + (size_t)k * 8, g + (size_t)k * 32 + 16, 8);
        PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
        WORK_LAP(WK_D_COPY_NS, tw);
        PHASE(WK_PH_D_LSTILL);
        hal_gfx_job_done();
        WORK_ADD(WK_DRAW_FROZEN, 1);
        WORK_ADD(WK_COPY_BYTES, nv * 8);
        fz_stat.frozen_b += vbytes + ibytes;
        target_drawn();
        return;
    }
    if (j->fz_mode == 2) {                      /* frozen: the header alone */
        uint8_t *fb = (uint8_t *)hal_gfx_job_space(draw_run, head);
        memcpy(fb, j, head);
        PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
        WORK_LAP(WK_D_COPY_NS, tw);
        PHASE(WK_PH_D_LSTILL);
        hal_gfx_job_done();
        WORK_ADD(WK_DRAW_FROZEN, 1);
        fz_stat.frozen_b += vbytes + ibytes;
        target_drawn();
        return;
    }
    if (j->fz_mode)
        fz_stat.kept_b += vbytes + ibytes;
    else
        fz_stat.copied_b += vbytes + ibytes;
#endif
    uint8_t *buf = (uint8_t *)hal_gfx_job_space(draw_run, head + vbytes + ibytes);
    WORK_ADD(WK_COPY_BYTES, vbytes + ibytes);
    WORK_ADD(WK_DRAW_LIT, j->light != 0);
    memcpy(buf, j, head);
    memcpy(buf + head, hle_ptr(vfrom), vbytes);
    if (ibytes)
        memcpy(buf + head + vbytes, hle_ptr(idx), ibytes);
    PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
    WORK_LAP(WK_D_COPY_NS, tw);
    PHASE(WK_PH_D_LSTILL);
    if (j->light && vfrom == verts && !light_still(buf + head, verts, vbytes)) {
        const uint32_t none = 0;
        memcpy(buf + offsetof(draw_job, light), &none, sizeof none);
#ifdef SR2_FAST_INACCURACY
        if (j->fz_mode) {                       /* not its source's copy: nothing kept under the source's key */
            memcpy(buf + offsetof(draw_job, fz_mode), &none, sizeof none);
            fz_src_ban(j->fz_v);
        }
#endif
    }
    WORK_LAP(WK_D_LSTILL_NS, tw);
    hal_gfx_job_done();
    if (vst.on)
        vstat_draw(fvf, verts, vbytes, idx, ibytes, j->light);
    target_drawn();
}

void d3d_draw(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni)
{
    WORK_T0V(t);                                /* src/dx6's time, with its laps: one draw in four, work_laps=1 (work.h) */
    PHASE(WK_PH_D_LITOF);
    draw_body(prim, fvf, verts, nv, idx, ni);
    PHASE(WK_PH_GAME);
    WORK_LAP(WK_DX6_DRAW_NS, t);
}

#ifdef SR2_FAST_INACCURACY
/* A draw whose vertices (and indices) the caller does not make itself: `gen` makes them on
 * the render thread from `payload` (copied into the job): nv x stride vertex bytes, then ni
 * 16-bit indices when ni is not zero, as DrawPrimitive / DrawIndexedPrimitive with those
 * vertices would draw them (no lighting, no freeze, no fade). Pretransformed (XYZRHW) or
 * untransformed (XYZ: the transforms set now, as d3d_draw records them). docs/design.md D14,
 * fast builds only: the sprite pass's and the grid pass's native draws (src/hle/exe). */
static void draw_gen_body(uint32_t prim, uint32_t fvf, uint32_t nv, uint32_t ni, d3d_vgen gen, const void *payload, uint32_t bytes)
{
    static draw_job hdr;
    defaults();
    const uint32_t pos = fvf & 0xe;
    if (!nv || nv > 65536 || ni > 3 * 65536 || !gen || hal_gfx_ready() || (pos != 0x4 && pos != 0x2) || (fvf & 0x10))
        return;
    WORK_ADD(WK_DRAWS, 1);
    WORK_ADD(WK_DRAW_VERTS, nv);
    draw_job *j = &hdr;
    j->prim = prim, j->fvf = fvf, j->nv = nv, j->ni = ni, j->stride = fvf_size(fvf), j->pos = pos;
    j->has_idx = ni != 0, j->tw = HAL_GFX_W, j->th = HAL_GFX_H;
    j->light = 0, j->lights.n = 0;
    j->gen = gen;
    float minz, maxz;
    viewport_of(&j->vx, &j->vy, &j->vw, &j->vh, j->clip, &minz, &maxz);
    if (pos == 0x2)
        memcpy(j->world, world, sizeof world);
    {
        hal_draw_state ds_;
        draw_state(&ds_, pos == 0x4, j->vx, j->vy, j->vw, j->vh, minz, maxz);
        memcpy(j->s_core, &ds_, DS_CORE);
    }
    const size_t head = offsetof(draw_job, lights) + offsetof(lightset, l);
    j->hdr = (uint32_t)head;
    j->fz_mode = j->fz_id = j->fz_fade = 0, j->fz_v = j->fz_i = 0, j->fz_epoch = fz_epoch;
    j->fd_apply = 0;
    uint8_t *buf = (uint8_t *)hal_gfx_job_space(draw_run, head + bytes);
    memcpy(buf, j, head);
    memcpy(buf + head, payload, bytes);
    hal_gfx_job_done();
    WORK_ADD(WK_COPY_BYTES, bytes);
    target_drawn();
}

void d3d_draw_gen(uint32_t prim, uint32_t fvf, uint32_t nv, d3d_vgen gen, const void *payload, uint32_t bytes)
{
    WORK_T0V(t);                                /* as d3d_draw: sampled, work_laps=1 */
#ifdef SR2_HOTPROBE
    void sr2hp_draw_note(int kind, uint32_t nv);
    sr2hp_draw_note(2, nv);
#endif
    draw_gen_body(prim, fvf, nv, 0, gen, payload, bytes);
    WORK_LAP(WK_DX6_DRAW_NS, t);
}

void d3d_draw_gen_indexed(uint32_t prim, uint32_t fvf, uint32_t nv, uint32_t ni, d3d_vgen gen, const void *payload, uint32_t bytes)
{
    WORK_T0V(t);                                /* as d3d_draw: sampled, work_laps=1 */
#ifdef SR2_HOTPROBE
    void sr2hp_draw_note(int kind, uint32_t nv);
    sr2hp_draw_note(2, nv);
#endif
    draw_gen_body(prim, fvf, nv, ni, gen, payload, bytes);
    WORK_LAP(WK_DX6_DRAW_NS, t);
}
#endif

void d3d_clear(uint32_t vp, uint32_t n, uint32_t rects, uint32_t flags, uint32_t color, float z)
{
    (void)vp;
    if (hal_gfx_ready())
        return;
    PROF_BEGIN(t_clear);
    for (uint32_t i = 0; i < n && rects; i++) {
        const int32_t *r = (const int32_t *)hle_ptr(rects + 16 * i);
        hal_gfx_clear(r[0], r[1], r[2], r[3], (int)(flags & 3), color, z);
        if (flags & 1) {
            if (r[0] <= 0 && r[1] <= 0 && r[2] >= (int32_t)HAL_GFX_W && r[3] >= (int32_t)HAL_GFX_H) {
                cleared.on = 1, cleared.w = HAL_GFX_W, cleared.h = HAL_GFX_H;
                cleared.rgba[0] = (uint8_t)(color >> 16), cleared.rgba[1] = (uint8_t)(color >> 8);
                cleared.rgba[2] = (uint8_t)color, cleared.rgba[3] = (uint8_t)(color >> 24);
            } else
                target_drawn();
        }
    }
    PROF_END(PROF_B_CLEAR, t_clear);
}

/* the platform's call at each presented frame, on the game's thread, before
 * the present (platform/common/autosave.c) */
void (*dx6_frame_hook)(void);

void d3d_present(void)
{
    if (dx6_frame_hook)
        dx6_frame_hook();
    WORK_T0(t_present);
    presents++;
    static int vstat_asked;
    if (!vstat_asked) {
        const char *e = getenv("SR2_VSTAT");
        vstat_asked = 1, vst.on = e && *e == '1';
    }
    if (vst.on)
        vstat_frame();
#ifdef SR2_FAST_INACCURACY
    if (++fz_frame % 600 == 0 && (vst.on || fz_stat.ids)) {
        PROF_WROTE();
        fprintf(stderr, "[freeze] frame %u: a frame %.1f KB drawn frozen, %.1f KB copied to keep, %.1f KB copied | %u frozen so far (%u KB kept), %u found changed, %u without room, %u lit sources banned | fades handed over %u (scans %u), made here %u (unfrozen %u, newly frozen %u, other draws %u, lit %u, lifted paths %u, flagged %u, loads %u), sent %u\n",
                fz_frame, fz_stat.frozen_b / 600.0 / 1024, fz_stat.kept_b / 600.0 / 1024, fz_stat.copied_b / 600.0 / 1024,
                fz_next - 1, (unsigned)(fz_bytes / 1024), fz_stat.dirty, fz_stat.full, fz_stat.banned, fd_stat.deferred,
                fd_stat.scans, fd_stat.flushed, fd_stat.why[0], fd_stat.why[1], fd_stat.why[2], fd_stat.why[3], fd_stat.why[4], fd_stat.why[5],
                fd_stat.why[6], fd_stat.sent);
        fprintf(stderr, "[freeze] %u frozen meshes made new by a free\n", fz_pg_new);
        if (fz_over.ids | fz_over.tab | fz_over.fade | fz_over.src | fz_over.fd | fz_over.seq)
            fprintf(stderr, "[freeze] limits reached: ids %u, meshes %u, fades %u, lit sources %u, stale fades %u, prefetch %u\n",
                    fz_over.ids, fz_over.tab, fz_over.fade, fz_over.src, fz_over.fd, fz_over.seq);
        fz_stat.frozen_b = fz_stat.kept_b = fz_stat.copied_b = 0;
        if (dl_stat.made || dl_stat.outside)
            fprintf(stderr, "[lit_direct] frame %u: %u output arrays made whole for a partial draw, %u draws over a part left unwritten\n",
                    fz_frame, dl_stat.made, dl_stat.outside);
    }
#endif
    pending_send();
    WORK_NS(WK_DX6_PRESENT_NS, t_present);
    hal_gfx_present();
    far_adapt();
    PROF_FRAME();
}
