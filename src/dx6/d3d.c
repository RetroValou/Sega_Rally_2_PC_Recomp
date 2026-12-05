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
#include <time.h>
#include "win32hle.h"
#include "hal.h"
#include "prof.h"
#include "work.h"
#include "dx6.h"
#include "d3d_math.h"
#if defined(SR2_DRAWCAP) || defined(SR2_DRAWBENCH)
#include "d3d/drawcap.h"                        /* the draw capture and its replay (study builds) */
#endif
/* the draw bench's variants of the drawing (study/vita_drawbench): tried in its build only, each a
 * bit of its pass's `variant=` (drawcap.c), checked by the jobs' fingerprints; else compiled out */
#ifdef SR2_DRAWBENCH
static uint32_t db_variant;
#define DB_VAR(b) (db_variant & (b))
#else
#define DB_VAR(b) 0
#endif
enum { DBV_PREFETCH = 1, DBV_STATE_MEMO = 2 };
#ifdef SR2_DRAWBENCH
static uint32_t ds_gen = 1;                     /* raised when the render states, the texture or the viewport change */
#define DS_GEN_BUMP(c) (ds_gen += (c) != 0)
#else
#define DS_GEN_BUMP(c) ((void)0)
#endif
#ifndef SR2_DRAWCAP
#define DCAP_HOLD() ((void)0)
#define DCAP_NOW(...) ((void)0)
#define DCAP(...) ((void)0)
#endif

static uint32_t rs[256];                /* render states */
static float world[16], view[16], proj[16];   /* the game's thread's copies (GetTransform, the draws' world) */
static uint32_t cur_vp, cur_tex;        /* viewport object, texture's surface */
#define MAX_HANDLES 4096
static uint32_t handle_surf[MAX_HANDLES];   /* TEXTUREHANDLE -> surface */

static void mul(const float *a, const float *b, float *r);
static uint32_t presents;
#ifdef SR2_FAST_INACCURACY
static void fz_reset(void);              /* the frozen scenery forgotten (below) */
static int fz_reset_why;                 /* its cause, for SR2_FZ_LOG */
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

#ifdef SR2_FAST_INACCURACY
/* The scenery's skip (d3d/skip.c; docs/game/hle/exe/scene_skip.md): a digest of the state the game
 * sets, the render states, the texture and the viewport object (not the world matrix: the camera's,
 * taken current by every draw), an XOR of one mixed word per value updated at each change; and the
 * count of the changes made while a capture is on (an item's draw that changes a state is never
 * replayed). Equal digests, the same state (to a 2^-64 chance). */
static uint64_t st_dig;
static int sk_capturing;
static uint32_t sk_changes, sk_xforms;
static uint32_t sk_dl_n, sk_dl_lo, sk_dl_hi, sk_dl_src, sk_dl_direct;   /* the item's d3d_defer_light calls, the last one's range */
static inline uint64_t dig_mix(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
#define DIG(k, v) dig_mix(((uint64_t)(k) << 32) | (uint32_t)(v))
#define SK_CHANGE(c) do { if (sk_capturing && (c)) sk_changes++; } while (0)
static inline void set_tex(uint32_t t)
{
    DS_GEN_BUMP(t != cur_tex);
    SK_CHANGE(t != cur_tex);
    st_dig ^= DIG(256, cur_tex) ^ DIG(256, t);
    cur_tex = t;
}
#else
#define SK_CHANGE(c) ((void)0)
#define set_tex(t) (cur_tex = (t))
#endif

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
#ifdef SR2_FAST_INACCURACY
    st_dig = DIG(256, cur_tex) ^ DIG(257, cur_vp);
    for (int i = 0; i < 256; i++)
        st_dig ^= DIG(i, rs[i]);
#endif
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

#include "d3d/detail.c"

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
    DCAP(DC_RS, NULL, 0, 2, state, value);
    defaults();
    WORK_ADD(WK_STATE_CALLS, 1);
    if (state >= 256)
        return;
    SK_CHANGE(rs[state] != value);
    DS_GEN_BUMP(rs[state] != value);
#ifdef SR2_FAST_INACCURACY
    st_dig ^= DIG(state, rs[state]) ^ DIG(state, value);
#endif
    rs[state] = value;
    if (state == 1) {                   /* TEXTUREHANDLE: the legacy way to set a texture */
        set_tex(value && value < MAX_HANDLES ? handle_surf[value] : 0);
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
    DCAP(DC_XFORM, m, 64, 1, type);
    defaults();
    float *t = type == 1 ? world : type == 2 ? view : type == 3 ? proj : NULL;
    if (!t) {
        once("SetTransform of an unknown type");
        return;
    }
    /* the world matrix is no change for the skip: its replay sets it again, as mesh_draw does
     * first (MGameGL's device +0x148, MGameD3D 0x10005dd0); any transform call is counted */
    SK_CHANGE(t != world && memcmp(t, m, 16 * sizeof *t) != 0);
#ifdef SR2_FAST_INACCURACY
    sk_xforms += sk_capturing;
#endif
    memcpy(t, m, 16 * sizeof *t);
    if (t != world)
        mat_send(type, t);
    WORK_ADD(WK_STATE_CALLS, 1);
}

/* MultiplyTransform: the matrix becomes m x itself (Direct3D: the new one
 * applied first). Not called by the game in any run measured. */
void d3d_multiply_transform(uint32_t type, const float *m)
{
    DCAP(DC_MULXFORM, m, 64, 1, type);
    defaults();
    float *t = type == 1 ? world : type == 2 ? view : type == 3 ? proj : NULL, r[16];
    if (!t) {
        once("MultiplyTransform of an unknown type");
        return;
    }
    mul(m, t, r);
    SK_CHANGE(1);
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
    DCAP(DC_VIEWPORT, NULL, 0, 1, vp);
    DS_GEN_BUMP(vp != cur_vp);
    SK_CHANGE(vp != cur_vp);
#ifdef SR2_FAST_INACCURACY
    st_dig ^= DIG(257, cur_vp) ^ DIG(257, vp);
#endif
    cur_vp = vp;
}

#include "d3d/lighting.c"

void d3d_texture(uint32_t surface)
{
    DCAP(DC_TEXTURE, NULL, 0, 1, surface);
    WORK_ADD(WK_STATE_CALLS, 1);
    set_tex(surface);
}

void d3d_texture_handle(uint32_t handle, uint32_t surface)
{
    DCAP(DC_TEX_HANDLE, NULL, 0, 2, handle, surface);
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

/* textures released or made (course_native's kept states name a texture id): the kept records'
 * generation (d3d/skip.c d3d_kept_gen) moves with it */
static uint32_t tex_gen;
#include "d3d/surfaces.c"

#include "d3d/native_bg.c"

static void surface_written_body(uint32_t s);
void d3d_surface_written(uint32_t s)
{
    DCAP(DC_SURF_WRITTEN, NULL, 0, 1, s);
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
    DCAP(DC_SURF_GONE, NULL, 0, 1, s);
    pending_drop(s);
#ifdef SR2_FAST_INACCURACY
    if (MEM32(s + S_HAL))
        fz_reset_why = 2, fz_reset();           /* a texture released: the same */
#endif
    if (MEM32(s + S_HAL))
        hal_gfx_texture_free((int)MEM32(s + S_HAL)), tex_gen++;
    MEM32(s + S_HAL) = 0;
    if (cur_tex == s)
        set_tex(0);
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
#ifdef SR2_SCENETAG
    {
        extern uint32_t sr2_scene_tag;
        s->flow = (uint8_t)(sr2_scene_tag < 255 ? sr2_scene_tag : 255);
    }
#endif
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
#ifdef SR2_FAST_INACCURACY
    if (!pretransformed && sky_far()) {         /* the sky at the far depth (d3d/detail.c) */
        s->z_min = maxz;
        s->z_write = 0;
        s->z_func = 4;                          /* D3DCMP_LESSEQUAL */
    }
#endif
}

/* the part of hal_draw_state the game's thread decides: up to the transform's fields */
#define DS_CORE offsetof(hal_draw_state, xform)

/* A draw: what the transform reads, taken at the call (the game may change
 * its vertices and states right after). The game's thread fills one, sends it
 * as a record (draw_rec below) followed by the raw vertices and the indices; the
 * transform itself (draw_run) is a hal_gfx_job: on the render thread when the
 * platform has one (study/vita-optimisation.md C1), which rebuilds the draw from
 * the record, the same arithmetic in the same order either way. */
typedef struct {
    uint32_t prim, fvf, nv, ni, stride, pos, has_idx, tw, th;
    uint32_t light;                   /* d3d_defer_light's generation to light the vertices with, or 0 */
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

/* A draw as the command list carries it (2026-11-20, platform/vita/docs/performance-facts.md
 * §4s: the whole draw_job, 296 bytes, was a third to half of the list): the fields every draw
 * has, then only the blocks that differ from the draw recorded before it, in this order:
 *   DR_GEN    d3d_draw_gen's maker (a pointer)
 *   (audit)   fz_pg, fz_dbg, fz_verts, fz_vfrom (SR2_FREEZE_AUDIT builds: every draw)
 *   DR_FADE   fd_from, fd_to, fd_t (fz_mode 5, or DR_FDAPPLY)
 *   DR_VP     vx, vy, vw, vh, clip[4], tw, th (the viewport: unchanged between the measured draws)
 *   DR_STATE  s_core (the same as the draw before in 68-88 % of the draws)
 *   DR_WORLD  world (45-57 %), sent only for a draw that reads it (untransformed, or lit by the device)
 *   DR_LIGHTS lightset up to its n used lights (a draw lit by the device only: unused in 99 % of them)
 * The draw's vertices follow at `hdr` (a multiple of 8). The render thread keeps the
 * blocks of the last record that carried them (r_job): the records are carried out in the order
 * they were made, so it holds what the game's thread last sent (rec_sent). A block not sent is the
 * same bytes as the one held: the draw is rebuilt as it was recorded, exact by construction. */
enum { DR_GEN = 1, DR_FADE = 2, DR_VP = 4, DR_STATE = 8, DR_WORLD = 16, DR_LIGHTS = 32, DR_IDX = 64, DR_FDAPPLY = 128 };
typedef struct {
    uint32_t nv, ni, fvf, light, fz_v, fz_i;
    uint32_t fz_id : 16, fz_epoch : 16;          /* fz_epoch <= 0x3FFF (fz_reset) */
    uint32_t hdr : 12, prim : 3, fz_mode : 3, fz_fade : 1, flags : 8;   /* hdr < ~1 900 (64 lights at most) */
} draw_rec;
_Static_assert(sizeof(draw_rec) == 32, "draw_rec: 32 bytes");
#define DR_VP_BYTES (8 * sizeof(float) + 2 * sizeof(uint32_t))

static struct {                         /* the game's thread: the blocks last put in the list */
    int valid;
    float vp[8];
    uint32_t tw, th;
    uint8_t s_core[DS_CORE];
    float world[16];
} rec_sent;
static draw_job r_job;                  /* the render thread: the draw rebuilt, the blocks held */
static void draw_run(const void *data);
static void draw_exec(const draw_job *j, const uint8_t *const payload);

static inline uint8_t *rec_block(uint8_t *p, const void *src, size_t n)
{
    memcpy(p, src, n);
    return p + n;
}

/* the record of draw j into the list (draw_run's job) with `extra` bytes after it, which the caller
 * fills (the vertices, indices or colours); returns where they go, *recp the record (patched after).
 * Inlined, as rec_get: their callers are placed in the console's hot order (platform/vita/layout),
 * they are not */
static inline __attribute__((always_inline)) uint8_t *rec_put(const draw_job *j, size_t extra, draw_rec **recp)
{
    const int devlit = (j->fvf & 0x10) && !(j->fvf & 0x40);
    const int fade = j->fz_mode == 5 || j->fd_apply;
    const float vp[8] = { j->vx, j->vy, j->vw, j->vh, j->clip[0], j->clip[1], j->clip[2], j->clip[3] };
    uint32_t fl = (j->gen ? DR_GEN : 0) | (fade ? DR_FADE : 0) | (j->has_idx ? DR_IDX : 0) | (j->fd_apply ? DR_FDAPPLY : 0) |
                  (devlit ? DR_LIGHTS : 0);
    if (!rec_sent.valid || memcmp(rec_sent.vp, vp, sizeof vp) || rec_sent.tw != j->tw || rec_sent.th != j->th)
        fl |= DR_VP;
    if (!rec_sent.valid || memcmp(rec_sent.s_core, j->s_core, DS_CORE))
        fl |= DR_STATE;
    if ((j->pos == 0x2 || devlit) && (!rec_sent.valid || memcmp(rec_sent.world, j->world, sizeof rec_sent.world)))
        fl |= DR_WORLD;
    const size_t lb = offsetof(lightset, l) + (size_t)j->lights.n * sizeof j->lights.l[0];
    size_t hdr = sizeof(draw_rec) + (fl & DR_GEN ? sizeof j->gen : 0) +
#ifdef SR2_FREEZE_AUDIT
                 4 * sizeof(uint32_t) +
#endif
                 (fl & DR_FADE ? 3 * sizeof(uint32_t) : 0) + (fl & DR_VP ? DR_VP_BYTES : 0) + (fl & DR_STATE ? DS_CORE : 0) +
                 (fl & DR_WORLD ? sizeof j->world : 0) + (fl & DR_LIGHTS ? lb : 0);
    hdr = (hdr + 7) & ~(size_t)7;
    if (hdr > 0xFFF) {                          /* never: the lights are at most JOB_LIGHTS */
        fprintf(stderr, "[d3d] a draw record of %u bytes\n", (unsigned)hdr);
        abort();
    }
    uint8_t *b = (uint8_t *)hal_gfx_job_space(draw_run, hdr + extra);
    draw_rec *r = (draw_rec *)(void *)b;
    r->nv = j->nv, r->ni = j->ni, r->fvf = j->fvf, r->light = j->light, r->fz_v = j->fz_v, r->fz_i = j->fz_i;
    r->fz_id = j->fz_id & 0xFFFFu, r->fz_epoch = j->fz_epoch & 0xFFFFu, r->hdr = (uint32_t)hdr & 0xFFFu;
    r->prim = j->prim & 7u, r->flags = fl & 0xFFu, r->fz_mode = j->fz_mode & 7u, r->fz_fade = j->fz_fade != 0;
    uint8_t *p = b + sizeof *r;
    if (fl & DR_GEN)
        p = rec_block(p, &j->gen, sizeof j->gen);
#ifdef SR2_FREEZE_AUDIT
    const uint32_t au[4] = { j->fz_pg, j->fz_dbg, j->fz_verts, j->fz_vfrom };
    p = rec_block(p, au, sizeof au);
#endif
    if (fl & DR_FADE) {
        p = rec_block(p, &j->fd_from, 4);
        p = rec_block(p, &j->fd_to, 4);
        p = rec_block(p, &j->fd_t, 4);
    }
    if (fl & DR_VP) {
        p = rec_block(p, vp, sizeof vp);
        p = rec_block(p, &j->tw, 4);
        p = rec_block(p, &j->th, 4);
        memcpy(rec_sent.vp, vp, sizeof vp), rec_sent.tw = j->tw, rec_sent.th = j->th;
    }
    if (fl & DR_STATE)
        p = rec_block(p, j->s_core, DS_CORE), memcpy(rec_sent.s_core, j->s_core, DS_CORE);
    if (fl & DR_WORLD)
        p = rec_block(p, j->world, sizeof j->world), memcpy(rec_sent.world, j->world, sizeof rec_sent.world);
    if (fl & DR_LIGHTS)
        p = rec_block(p, &j->lights, lb);
    rec_sent.valid = 1;
    *recp = r;
    return b + hdr;
}

/* the render thread: the draw rebuilt from its record into r_job; returns its payload (the vertices) */
static inline __attribute__((always_inline)) const uint8_t *rec_get(const void *data, const draw_job **jp)
{
    const draw_rec *r = (const draw_rec *)data;
    const uint8_t *p = (const uint8_t *)data + sizeof *r;
    draw_job *j = &r_job;
    const uint32_t fl = r->flags;
    j->prim = r->prim, j->fvf = r->fvf, j->nv = r->nv, j->ni = r->ni, j->stride = fvf_size(r->fvf), j->pos = r->fvf & 0xe;
    j->has_idx = (fl & DR_IDX) != 0, j->light = r->light, j->fz_id = r->fz_id, j->fz_mode = r->fz_mode, j->fz_fade = r->fz_fade;
    j->fz_epoch = r->fz_epoch, j->fz_v = r->fz_v, j->fz_i = r->fz_i, j->fd_apply = (fl & DR_FDAPPLY) != 0;
    j->gen = NULL;
    if (fl & DR_GEN)
        memcpy(&j->gen, p, sizeof j->gen), p += sizeof j->gen;
#ifdef SR2_FREEZE_AUDIT
    memcpy(&j->fz_pg, p, 4), memcpy(&j->fz_dbg, p + 4, 4), memcpy(&j->fz_verts, p + 8, 4), memcpy(&j->fz_vfrom, p + 12, 4);
    p += 16;
#endif
    if (fl & DR_FADE) {
        memcpy(&j->fd_from, p, 4), memcpy(&j->fd_to, p + 4, 4), memcpy(&j->fd_t, p + 8, 4);
        p += 12;
    }
    if (fl & DR_VP) {
        float vp[8];
        memcpy(vp, p, sizeof vp);
        j->vx = vp[0], j->vy = vp[1], j->vw = vp[2], j->vh = vp[3];
        memcpy(j->clip, vp + 4, sizeof j->clip);
        memcpy(&j->tw, p + sizeof vp, 4), memcpy(&j->th, p + sizeof vp + 4, 4);
        p += DR_VP_BYTES;
    }
    if (fl & DR_STATE)
        memcpy(j->s_core, p, DS_CORE), p += DS_CORE;
    if (fl & DR_WORLD)
        memcpy(j->world, p, sizeof j->world), p += sizeof j->world;
    if (fl & DR_LIGHTS) {
        uint32_t n;
        memcpy(&n, p + offsetof(lightset, n), sizeof n);
        memcpy(&j->lights, p, offsetof(lightset, l) + (size_t)n * sizeof j->lights.l[0]);
    } else
        j->lights.n = 0;
    *jp = j;
    return (const uint8_t *)data + r->hdr;
}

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
#include "d3d/skip.c"

static void draw_run(const void *data)
{
    const draw_job *j;
    const uint8_t *const payload = rec_get(data, &j);   /* the record's draw rebuilt, its vertices */
    draw_exec(j, payload);
}

static void draw_exec_body(const draw_job *j, const uint8_t *const payload);
#if defined(SR2_DRAWBENCH) || (defined(SR2_PROF) && defined(SR2_WORK))
int sr2_ds_push(int part);                      /* platform/gl/gfx_thread.c: the bench's split of core 1's draws */
void sr2_ds_pop(int pushed);
#define DS_PUSH(part) sr2_ds_push(part)
#define DS_POP(k) sr2_ds_pop(k)
#else
#define DS_PUSH(part) 0
#define DS_POP(k) ((void)(k))
#endif
/* draw_exec's own parts in that split: the numbers of platform/gl/gfx_gl.h's SR2_DS_GEN.. SR2_DS_CONV
 * (src/ does not include the platform's header; keep the two in step) */
enum { DS_GEN = 8, DS_FADE, DS_FZ, DS_LIGHT, DS_PROD, DS_SETUP, DS_CONV };
/* a draw carried out on the render thread (draw_run's, and the course's job: d3d/skip.c course_run) */
static void draw_exec(const draw_job *j, const uint8_t *const payload)
{
#if defined(SR2_DRAWBENCH) || (defined(SR2_PROF) && defined(SR2_WORK))
    const int ds = sr2_ds_push(0);              /* gfx_gl.h SR2_DS_OUR: our part, less what the backend does */
    draw_exec_body(j, payload);
    sr2_ds_pop(ds);
#else
    draw_exec_body(j, payload);
#endif
}

static void draw_exec_body(const draw_job *j, const uint8_t *const payload)
{
    static hal_vertex vbuf[65536 * 4 / 3 + 1];  /* 65 536 vertices, or as many lit ones (48 bytes each) */
    const uint8_t *raw = payload;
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
        const int ds_g = DS_PUSH(DS_GEN);
        j->gen(raw, gen_buf, j->nv);
        DS_POP(ds_g);
        PROF_SEND(PROF_B_GEN, t_gen, sampled);
        raw = gen_buf;
    }
    if (j->fd_apply) {                          /* a handed-over fade (a lit draw's source): made in this copy first */
        PROF_SBEGIN(t_fade, sampled);
        const int ds_f = DS_PUSH(DS_FADE);
        mesh_color_fade((mesh_vertex *)(void *)(uintptr_t)raw, GUEST(mesh_vertex, j->fd_from), GUEST(mesh_vertex, j->fd_to), j->nv,
                        j->fd_t);
        DS_POP(ds_f);
        PROF_SEND(PROF_B_FADE, t_fade, sampled);
    }
    /* `fade_gpu` (1 by default; TODO « the colour fades on the GPU », 2026-11-29): a frozen unlit 3D draw
     * whose fade was handed over (fz_mode 5) keeps its copy as it is and is converted with the fade's two
     * colour sets, A in the diffuse, B in the specular's rgb (its alpha, the vertex fog, kept): the shader
     * blends them by t (hal_draw_state fade). The conversion no longer changes while the fade goes on, so
     * it stays kept (and in the GPU's buffers); t alone changes. The game rounds each channel after the
     * blend, the GPU does not: at most one level of 255 apart. The copy's later draws (fz_mode 2) carry the
     * last t; a draw that cannot (lit, specular added) makes the colours in the copy first, as before. */
    uint32_t fzm = j->fz_mode;
    int gfade = 0;
    float gft = 0.0f;
    if ((fzm == 5 || fzm == 2) && fade_gpu_on()) {
        fz_store_t *fs = &fz_store[j->fz_id];
        const int ok = !j->light && !j->gen && !j->fd_apply && j->pos == 0x2 && j->stride == 32 && (j->fvf & 0xD0) == 0xC0 &&
                       !j->s_core[offsetof(hal_draw_state, specular)] && fs->raw && fs->vb == j->nv * 32u &&
                       fs->ib == j->ni * 2u;
        if (fzm == 5 && ok) {
            if (fs->gf_on && (fs->gf_from != j->fd_from || fs->gf_to != j->fd_to))
                fz_conv_stale(j->fz_id);        /* other colour sets: converted again */
            fs->gf_on = 1, fs->gf_from = j->fd_from, fs->gf_to = j->fd_to, fs->gf_t = j->fd_t;
            gfade = 1, fzm = 2;
        } else if (fzm == 2 && fs->gf_on) {
            if (ok)
                gfade = 1;
            else if (fs->raw) {                 /* drawn otherwise now: the fade made in the copy, as fz_mode 5 does */
                mesh_color_fade((mesh_vertex *)(void *)fs->raw, GUEST(mesh_vertex, fs->gf_from), GUEST(mesh_vertex, fs->gf_to),
                                j->nv, fs->gf_t);
                fz_conv_stale(j->fz_id);
                fs->gf_on = 0;
            }
        }
        gft = fs->gf_t;
        static unsigned long n5, g5, g2, why[4];
        if (j->fz_mode == 5) {
            n5++, g5 += gfade;
            if (!gfade)
                why[j->light ? 0 : (j->fvf & 0xD0) != 0xC0 ? 1 : j->s_core[offsetof(hal_draw_state, specular)] ? 2 : 3]++;
        } else
            g2 += gfade;
        if (j->fz_mode == 5 && !(n5 & (n5 - 1)))
            fprintf(stderr, "[freeze] fade_gpu: %lu faded frozen draws, %lu by the GPU (and %lu after their fade); not: lit %lu, "
                            "layout %lu, specular %lu, other %lu\n", n5, g5, g2, why[0], why[1], why[2], why[3]);
    }
    /* `fade_lit_step` (1 by default, an approximation; 2026-11-29): a lit faded copy (MGameGL's lit path
     * reads those words as its normal's y and z, its lighting saturated by them) faded again in its copy
     * only when t moved by 1/16 since, or reached 0 or 1: its kept conversion drawn meanwhile */
    int lstep = 0;
    if (fzm == 5 && j->light && fade_lit_step_on()) {
        fz_store_t *fs = &fz_store[j->fz_id];
        const float t = j->fd_t;
        if (fs->gl_on && fs->gl_from == j->fd_from && fs->gl_to == j->fd_to && fs->raw && fs->vb == j->nv * 32u &&
            fs->ib == j->ni * 2u && fabsf(t - fs->gl_t) < 1.0f / 16.0f && !((t <= 0.0f || t >= 1.0f) && t != fs->gl_t))
            fzm = 2;                            /* the copy as faded at gl_t */
        else
            lstep = 1;
    }
    if (j->fz_mode) {
        PROF_SBEGIN(t_fz, sampled);
        const int ds_z = DS_PUSH(DS_FZ);
        raw = fz_raw(j, raw, fzm);
        DS_POP(ds_z);
        if (lstep && raw) {
            fz_store_t *fs = &fz_store[j->fz_id];
            fs->gl_on = 1, fs->gl_from = j->fd_from, fs->gl_to = j->fd_to, fs->gl_t = j->fd_t;
        }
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
    static uint32_t glight_gen, stamps;
    static int glight_ok, glight_why;           /* why_cpu below: to_gpu's refusal (-1..-5, lighting_defer.c) */
    /* `light_cull` (1; 2026-12-04, performance-facts §4z21): a snapshot with more point lights on than
     * the shader takes (Riviera's draws outside the game's items: every light counted, up to 72) is
     * made again for each of its draws with the draw's bounding sphere, the lights out of its reach
     * left out (exact: lighting_defer.c light_to_gpu); most then fit, and are lit by the GPU */
    static int light_cull = -1, glight_cull;
    static unsigned long cull_n, cull_ok, cull_v;
    if (light_cull < 0)
        light_cull = hal_option("light_cull", 1) != 0;
    const int lay_ok = pos == 0x2 && j->stride == 32 && (fvf & 0x40);
    if (gpu_light && j->light && j->light == lcur.gen && glight_gen != lcur.gen && lcur.to_gpu) {
        glight_gen = lcur.gen;
        const int r = lcur.to_gpu(lcur.snap, &glight, NULL);
        glight_ok = r > 0, glight_why = r > 0 ? 0 : -r;
        glight_cull = r == -5 && light_cull;
        glight.stamp = ++stamps ? stamps : ++stamps;
    }
    if (glight_cull && gpu_light && j->light && j->light == lcur.gen && glight_gen == lcur.gen && lay_ok && j->nv) {
        float lo[3], hi[3], sph[4];             /* the vertices' box, then the sphere around it */
        memcpy(lo, raw, 12), memcpy(hi, raw, 12);
        for (uint32_t i = 1; i < j->nv; i++) {
            float p[3];
            memcpy(p, raw + (size_t)i * 32, 12);
            for (int k = 0; k < 3; k++)
                lo[k] = p[k] < lo[k] ? p[k] : lo[k], hi[k] = p[k] > hi[k] ? p[k] : hi[k];
        }
        double r2 = 0;
        for (int k = 0; k < 3; k++) {
            sph[k] = (float)(0.5 * ((double)lo[k] + (double)hi[k]));
            const double e = 0.5 * ((double)hi[k] - (double)lo[k]) + fabs((double)sph[k] - 0.5 * ((double)lo[k] + (double)hi[k]));
            r2 += e * e;
        }
        sph[3] = (float)(sqrt(r2) * 1.000001);
        const int r = lcur.to_gpu(lcur.snap, &glight, sph);
        glight_ok = r > 0, glight_why = r > 0 ? 0 : -r;
        glight.stamp = ++stamps ? stamps : ++stamps;
        cull_n++, cull_ok += glight_ok, cull_v += glight_ok ? j->nv : 0;
        if (!(cull_n & (cull_n - 1)) && cull_n >= 1024)
            fprintf(stderr, "[d3d] light_cull: %lu draws over %d lights, %lu (%lu vertices) lit by the GPU once their lights "
                            "out of reach were left out\n", cull_n, HAL_LIGHTS_MAX, cull_ok, cull_v);
    }
    const int on_gpu = gpu_light && j->light && j->light == lcur.gen && lay_ok && lcur.to_gpu && glight_gen == lcur.gen &&
                       glight_ok;
    if (j->light && j->light == lcur.gen && !on_gpu) {
        /* why this draw is lit on the CPU (2026-12-04, performance-facts §4z21: course 4's CPU lighting
         * 2.2 ms a frame on core 1): 0 light_shader off, 1 the layout (position, stride, no diffuse),
         * 2 no to_gpu, 3-7 to_gpu's refusal 1-5; draws and vertices, written at powers of two */
        static unsigned long cpu_n, cpu_d[8], cpu_v[8];
        const int why = !gpu_light ? 0 : (pos != 0x2 || j->stride != 32 || !(fvf & 0x40)) ? 1 : !lcur.to_gpu ? 2
                      : glight_why >= 1 && glight_why <= 5 ? 2 + glight_why : 2;
        cpu_d[why]++, cpu_v[why] += j->nv, cpu_n++;
        if (!(cpu_n & (cpu_n - 1)) && cpu_n >= 1024)
            fprintf(stderr, "[d3d] CPU lighting: %lu draws (vertices): shader off %lu (%lu), layout %lu (%lu), no to_gpu %lu (%lu), "
                            "tex coords %lu (%lu), kind 1-2 alpha/mask %lu (%lu), kind 4-5 alpha/mask %lu (%lu), kind 6-7/other %lu (%lu), "
                            "lights over max %lu (%lu)\n",
                    cpu_n, cpu_d[0], cpu_v[0], cpu_d[1], cpu_v[1], cpu_d[2], cpu_v[2], cpu_d[3], cpu_v[3], cpu_d[4], cpu_v[4],
                    cpu_d[5], cpu_v[5], cpu_d[6], cpu_v[6], cpu_d[7], cpu_v[7]);
#else
    if (j->light && j->light == lcur.gen) {     /* the deferred lighting, in this copy (d3d_defer_light) */
#endif
        PROF_BEGIN(t_light);
        const int ds_l = DS_PUSH(DS_LIGHT);
#ifdef SR2_FAST_INACCURACY
        if (raw != payload) {                   /* a frozen copy (freeze_lit): lit in a copy of it */
            static uint8_t lit_buf[65536 * 32 + 2 * 65536 * 3];
            const size_t vb = (size_t)j->nv * 32, ib = j->has_idx ? (size_t)j->ni * 2 : 0;
            if (vb + ib > sizeof lit_buf) {
                DS_POP(ds_l);
                return;
            }
            memcpy(lit_buf, raw, vb + ib);
            WORK_R_ADD(WR_CL_LITBUF, vb + ib);
            raw = lit_buf;
            idx = j->has_idx ? (const uint16_t *)(raw + vb) : NULL;
        }
#endif
        uint8_t *w = (uint8_t *)(uintptr_t)raw;
        for (uint32_t i = 0; i < j->nv; i++)
            lcur.fn(lcur.snap, w + (size_t)i * 32);
        DS_POP(ds_l);
        PROF_END(PROF_B_LIGHT, t_light);
    }
    const float *wv = NULL, *wvp = NULL;
    if (pos == 0x2) {
        PROF_SBEGIN(t_prod, sampled);
        const int ds_p = DS_PUSH(DS_PROD);
        r_products(j->world, &wv, &wvp);
        DS_POP(ds_p);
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
    const int ds_s = DS_PUSH(DS_SETUP);         /* the kept conversion looked up, the draw's state made */
    const int kept1 = fzm == 1 && fz_store[j->fz_id].raw && fz_store[j->fz_id].vb == j->nv * j->stride &&
                      fz_store[j->fz_id].ib == j->ni * 2;
    const int cacheable = (fzm == 2 || kept1) && !j->gen && !j->fd_apply && (!j->light || on_gpu) &&
                          (!(fvf & 0x10) || (fvf & 0x40));
    const uint32_t ckey = fvf | (uint32_t)j->stride << 16 | (uint32_t)pos << 24 | (uint32_t)gfade << 29 | (uint32_t)on_gpu << 31;
    const uint32_t cbytes = j->nv * (uint32_t)ostride;
    int uv_in = -1;
    const hal_vertex *cv = cacheable ? fz_conv_get(j->fz_id, ckey, cbytes, &uv_in) : NULL;
    hal_vertex *v = cv ? NULL : hal_gfx_vertex_space((int)j->nv + extra);
    if (!v && !cv)
        v = vbuf;
    hal_draw_state st;
    draw_state_of(j, &st);
    shader_xform(j, wv, wvp, &st);
    st.fade = (uint8_t)gfade, st.fade_t = gft;
    /* a wrapped texture whose coordinates all lie within [0, 1]: clamped (uv_clamp_on). The verdict
     * is the kept one (cv), else made in copy_all's pass below (« piste 3 »), else read apart */
    const int uv_ask = st.tex_wrap && st.texture > 0 && ((fvf >> 8) & 0xf) && uv_clamp_on() &&
                       !(on_gpu && glight.tg);  /* coordinates made by the shader (light_tg): the vertices' say nothing */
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
    DS_POP(ds_s);
    if (cv) {                                   /* converted before: drawn as kept */
        WORK_R_ADD(WR_CONV_KEPT_VERTS, j->nv);
        PROF_END(PROF_B_XFORM, t_xform);
        PROF_DRAW(&st, (int)j->prim, cv, (int)j->nv, idx, (int)j->ni);
        sr2_draw_src = 1u | 4u | (j->light ? 8u : 0u) | (on_gpu ? 16u : 0u);
        PROF_BEGIN(t_cdraw);
        /* from the platform's GPU copy of this version when it keeps one (§4s (e)), else as usual */
        if (!hal_gfx_draw_static(&st, (int)j->prim, (int)j->fz_id, fz_store[j->fz_id].cver, cv, (int)j->nv, idx, (int)j->ni))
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
    const int ds_c = DS_PUSH(DS_CONV);          /* the vertices converted for the platform */
    WORK_R_ADD(WR_CONV_VERTS, j->nv);
    if (!(fvf & 0x10) || (fvf & 0x40)) {        /* not lit by the device: the fields alone */
        int uv_copy = 0;
        if (!copy_all(v, ostride, raw, j->nv, j->stride, fvf, pos, off_diff, off_spec, off_tex, on_gpu,
                      uv_ask || cacheable ? &uv_copy : NULL)) {
            once("a draw with a position not a number or infinite: not drawn");
            DS_POP(ds_c);
            PROF_END(PROF_B_XFORM, t_xform);
            return;
        }
        if (uv_ask && uv_copy)
            st.tex_wrap = 0;
        if (gfade) {                            /* the fade's two colour sets (fade_gpu, above) */
            const fz_store_t *fs = &fz_store[j->fz_id];
            const uint8_t *A = (const uint8_t *)hle_ptr(fs->gf_from), *B = (const uint8_t *)hle_ptr(fs->gf_to);
            for (uint32_t i = 0; i < j->nv; i++) {
                uint32_t a, b;
                memcpy(&a, A + (size_t)i * 32 + 16, 4), memcpy(&b, B + (size_t)i * 32 + 16, 4);
                v[i].diffuse = a, v[i].specular = (b & 0x00FFFFFFu) | (v[i].specular & 0xFF000000u);
            }
        }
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
    DS_POP(ds_c);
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
#include "d3d/cullstat.c"

#ifdef SR2_DRAWBENCH
/* The draw bench's variants (DB_VAR above; study/vita_drawbench). DBV_STATE_MEMO: draw_state and
 * viewport_of are functions of the render states, the texture's and the viewport's guest words,
 * the sky layer and the target's size: when none changed since draw_body last made them (ds_gen
 * and the guest words compared), its job (a static) still holds what they made: nothing to do. */
static struct {
    int valid, pre;
    uint32_t gen, tex, vp, w, h;
    uint32_t vpw[10], texw[3];
    int sky;
} dsm;
static inline void ds_memo_words(uint32_t *vpw, uint32_t *texw)
{
    if (cur_vp)
        memcpy(vpw, hle_ptr(cur_vp + V_X), 10 * 4);
    if (cur_tex)
        texw[0] = MEM32(cur_tex + S_HAL), texw[1] = MEM32(cur_tex + S_CK), texw[2] = MEM32(cur_tex + S_DIRTY);
}
static uint32_t dsm_hits, dsm_tries;
static int ds_memo_hit(int pre)
{
    dsm_tries++;
    if (!dsm.valid || dsm.gen != ds_gen || dsm.tex != cur_tex || dsm.vp != cur_vp || dsm.pre != pre || dsm.sky != sky_layer ||
        dsm.w != HAL_GFX_W || dsm.h != HAL_GFX_H)
        return 0;
    uint32_t vpw[10] = { 0 }, texw[3] = { 0 };
    ds_memo_words(vpw, texw);
    if (cur_tex && (texw[2] || !texw[0]))       /* to upload: draw_state does it */
        return 0;
    const int hit = !memcmp(vpw, dsm.vpw, sizeof vpw) && !memcmp(texw, dsm.texw, sizeof texw);
    dsm_hits += (uint32_t)hit;
    return hit;
}
static void ds_memo_keep(int pre)                /* after draw_state: what it was made from */
{
    dsm.valid = 1, dsm.pre = pre, dsm.gen = ds_gen, dsm.tex = cur_tex, dsm.vp = cur_vp, dsm.sky = sky_layer;
    dsm.w = HAL_GFX_W, dsm.h = HAL_GFX_H;
    memset(dsm.vpw, 0, sizeof dsm.vpw), memset(dsm.texw, 0, sizeof dsm.texw);
    ds_memo_words(dsm.vpw, dsm.texw);
}

#ifdef SR2_FAST_INACCURACY
/* DBV_PREFETCH: the lines a draw reads asked for at once, so that their misses overlap (a
 * prefetch changes no result) */
static void draw_prefetch(const draw_job *j, uint32_t verts, uint32_t vb, uint32_t idx, uint32_t ib, uint32_t stride)
{
    for (size_t o = 0; o < offsetof(draw_job, lights) + 64; o += 32)
        __builtin_prefetch((const uint8_t *)j + o, 1);
    for (size_t o = 0; o < sizeof rec_sent; o += 32)
        __builtin_prefetch((const uint8_t *)&rec_sent + o);
    for (int o = 0; o < 48; o += 8)
        __builtin_prefetch(&rs[o]);
    __builtin_prefetch(world), __builtin_prefetch(world + 8), __builtin_prefetch(&dl), __builtin_prefetch(&shint);
    if (cur_vp)
        __builtin_prefetch(hle_ptr(cur_vp + V_X)), __builtin_prefetch(hle_ptr(cur_vp + V_X + 32));
    if (cur_tex)
        __builtin_prefetch(hle_ptr(cur_tex + S_HAL));
    if (!fz_tab)
        return;
    uint32_t v = verts;
    if (dl.on && stride == 32 && verts >= dl.lo && verts + vb <= dl.hi)
        v = dl.src + (verts - dl.lo);
    __builtin_prefetch(&fz_tab[(v * 2654435761u ^ idx * 40503u ^ vb) & (FZ_TAB - 1)]);
    __builtin_prefetch(&fz_pg[fz_pg_slot(v >> 12)]), __builtin_prefetch(&fz_mobile[(v >> 12) >> 5]);
    if (ib)
        __builtin_prefetch(&fz_pg[fz_pg_slot(idx >> 12)]);
    __builtin_prefetch(&fz_fade[(v * 2654435761u >> 11) & (FZ_FADE - 1)]);
    const uint32_t cur = fz_frame & 1, d = fz_seq_frame == fz_frame ? fz_seq_n : 0;
    if (d + 1 < FZ_SEQ)
        __builtin_prefetch(&fz_seq[cur][d], 1), __builtin_prefetch(&fz_seq[cur ^ 1][d + 1]);
}
#endif
#else
#define ds_memo_hit(pre) 0
#define ds_memo_keep(pre) ((void)0)
#define draw_prefetch(j, v, vb, i, ib, s) ((void)0)
#endif

static void draw_body(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni)
{
    static draw_job hdr;                        /* filled first: draw_state may make a job of its own */
    sk_call();
    defaults();
    if (!nv || nv > 65536 || !verts || hal_gfx_ready())
        return;
    WORK_T0S(tw);                               /* the split of WK_DX6_DRAW_NS, sampled with it (work.h) */
#ifdef SR2_PROF
    static unsigned prof_n;                     /* rec and vcopy timed on one draw in PROF_SAMPLE (prof.h) */
    const int ps = ++prof_n % PROF_SAMPLE == 0;
#endif
    PROF_SBEGIN(t_rec, ps);
    WORK_ADD(WK_DRAWS, 1), WORK_DRAW_TAG();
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
#ifdef SR2_FAST_INACCURACY
    if (DB_VAR(DBV_PREFETCH))
        draw_prefetch(j, verts, (uint32_t)vbytes, idx, (uint32_t)ibytes, stride);
#endif
    j->prim = prim, j->fvf = fvf, j->nv = nv, j->ni = idx ? ni : 0, j->stride = stride, j->pos = pos;
    j->has_idx = idx != 0, j->tw = HAL_GFX_W, j->th = HAL_GFX_H;
    j->gen = NULL;
    j->light = light_of(verts, vbytes, stride);
    const uint32_t vfrom = lit_read_from(verts, vbytes, j->light);   /* lit_direct: the source, else verts */
    WORK_LAP(WK_D_LITOF_NS, tw);
    PHASE(WK_PH_D_REC);
    float minz, maxz;
    const int memo = DB_VAR(DBV_STATE_MEMO) && ds_memo_hit(pos == 0x4);
    if (!memo)
        viewport_of(&j->vx, &j->vy, &j->vw, &j->vh, j->clip, &minz, &maxz);
    memcpy(j->world, world, sizeof world);
#ifdef SR2_FAST_INACCURACY
    sky_world(j->world);                        /* sky_far=2: the sky at the draw distance (d3d/detail.c) */
#endif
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
    if (!memo) {
        hal_draw_state ds_;
        draw_state(&ds_, pos == 0x4, j->vx, j->vy, j->vw, j->vh, minz, maxz);   /* uploads the texture if it changed */
        memcpy(j->s_core, &ds_, DS_CORE);
        if (DB_VAR(DBV_STATE_MEMO))
            ds_memo_keep(pos == 0x4);
    }
    WORK_LAP(WK_D_STATE_NS, tw);
    PHASE(WK_PH_D_FZ);
    /* the record (rec_put: what changed since the draw before), then the vertices and indices
     * straight from guest memory into the job (one copy: no staging buffer between them and the
     * command list) */
    PROF_SBEGIN(t_vcopy, ps);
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
    if (cullstat_on()) {
        cullstat_draw(j, vfrom);
#if defined(SR2_HOTPROBE) && defined(SR2_SCENETAG)
        void sr2hp_other_note(int other, int out);     /* platform/common/hotprobe.c: the other draws by call chain (study) */
        if (cs_last_out >= 0) {
            extern uint32_t sr2_scene_tag;
            sr2hp_other_note(sr2_scene_tag == 0 || sr2_scene_tag == 15 || sr2_scene_tag > 16, cs_last_out);
        }
#endif
    }
    sk_note(j, verts, idx, (uint32_t)vbytes, (uint32_t)ibytes);
    draw_rec *rec;
    if (j->fz_mode == 5) {                      /* frozen, the fade made where it is drawn: the header alone */
        rec_put(j, 0, &rec);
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
        uint8_t *fb = rec_put(j, (size_t)nv * 8, &rec);
        const uint8_t *g = (const uint8_t *)hle_ptr(j->fz_v);
        for (uint32_t k = 0; k < nv; k++)
            memcpy(fb + (size_t)k * 8, g + (size_t)k * 32 + 16, 8);
        PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
        WORK_LAP(WK_D_COPY_NS, tw);
        PHASE(WK_PH_D_LSTILL);
        hal_gfx_job_done();
        WORK_ADD(WK_DRAW_FROZEN, 1);
        WORK_ADD(WK_COPY_BYTES, nv * 8);
        WORK_ADD(WK_NF_FADE, nv * 8);
        fz_stat.frozen_b += vbytes + ibytes;
        target_drawn();
        return;
    }
    if (j->fz_mode == 2) {                      /* frozen: the header alone */
        rec_put(j, 0, &rec);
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
#ifndef SR2_FAST_INACCURACY
    draw_rec *rec;
#endif
    uint8_t *buf = rec_put(j, vbytes + ibytes, &rec);
    WORK_ADD(WK_COPY_BYTES, vbytes + ibytes);
#if defined(SR2_WORK) && defined(SR2_FAST_INACCURACY)
    WORK_ADD(fz_nf_why == STW_MOBPG ? WK_NF_MOBPG : WK_NF_OFF + (j->fz_mode == 1 ? STW_NEW : fz_nf_why), vbytes + ibytes);
    fz_nf_why = STW_N;
#endif
    WORK_ADD(WK_DRAW_LIT, j->light != 0);
    memcpy(buf, hle_ptr(vfrom), vbytes);
    if (ibytes)
        memcpy(buf + vbytes, hle_ptr(idx), ibytes);
    PROF_SEND(PROF_B_VCOPY, t_vcopy, ps);
    WORK_LAP(WK_D_COPY_NS, tw);
    PHASE(WK_PH_D_LSTILL);
    if (j->light && vfrom == verts && !light_still(buf, verts, vbytes)) {
        rec->light = 0;
#ifdef SR2_FAST_INACCURACY
        if (j->fz_mode) {                       /* not its source's copy: nothing kept under the source's key */
            rec->fz_mode = 0;
            if (!fz_lit_retry(j))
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
    DCAP(DC_DRAW, NULL, 0, 6, prim, fvf, verts, nv, idx, ni);
    WORK_T0V(t);                                /* src/dx6's time, with its laps: one draw in four, work_laps=1 (work.h) */
    PHASE(WK_PH_D_LITOF);
#ifdef SR2_FAST_INACCURACY
    if (sk_capturing && sr2_lit_study) {        /* the study's part (scene_lit_stat): only while an item is captured */
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        draw_body(prim, fvf, verts, nv, idx, ni);
        clock_gettime(CLOCK_MONOTONIC, &b);
        d3d_study_add(0, (uint64_t)((b.tv_sec - a.tv_sec) * 1000000000ll + (b.tv_nsec - a.tv_nsec)));
    } else
#endif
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
    if (sk_capturing)
        skc.bad++;                              /* a generated draw: an item drawing one is never replayed */
    defaults();
    const uint32_t pos = fvf & 0xe;
    if (!nv || nv > 65536 || ni > 3 * 65536 || !gen || hal_gfx_ready() || (pos != 0x4 && pos != 0x2) || (fvf & 0x10))
        return;
    WORK_ADD(WK_DRAWS, 1), WORK_DRAW_TAG();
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
    j->fz_mode = j->fz_id = j->fz_fade = 0, j->fz_v = j->fz_i = 0, j->fz_epoch = fz_epoch;
    j->fd_apply = 0;
    draw_rec *rec;
    uint8_t *buf = rec_put(j, bytes, &rec);
    memcpy(buf, payload, bytes);
    hal_gfx_job_done();
    WORK_ADD(WK_COPY_BYTES, bytes);
    WORK_ADD(WK_NF_GEN, bytes);
    target_drawn();
}

void d3d_draw_gen(uint32_t prim, uint32_t fvf, uint32_t nv, d3d_vgen gen, const void *payload, uint32_t bytes)
{
    DCAP_HOLD();
#ifdef SR2_DRAWCAP
    dcap_draw_gen(dcap_v_, prim, fvf, nv, 0, 0, gen, payload, bytes);
#endif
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
    DCAP_HOLD();
#ifdef SR2_DRAWCAP
    dcap_draw_gen(dcap_v_, prim, fvf, nv, ni, 1, gen, payload, bytes);
#endif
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
    DCAP(DC_CLEAR, NULL, 0, 6, vp, n, rects, flags, color, DCAP_F(z));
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
    DCAP(DC_PRESENT, NULL, 0, 0);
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
    cullstat_frame();
#if defined(SR2_HOTPROBE) && defined(SR2_SCENETAG)
    if (cst.on) {
        void sr2hp_other_frame(uint32_t step);
        uint32_t st = 0, fr = 0;
        if (dx6_now)
            dx6_now(&st, &fr);
        sr2hp_other_frame(st);
    }
#endif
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
    detail_frame();
#ifdef SR2_DRAWCAP
    dcap_present_end();                         /* the frame's fingerprints; the capture's start and end */
#endif
    PROF_FRAME();
}

#if defined(SR2_DRAWCAP) || defined(SR2_DRAWBENCH)
#include "d3d/drawcap.c"                        /* the capture and the replay (study builds) */
#endif
