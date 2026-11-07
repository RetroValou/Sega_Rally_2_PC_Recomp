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
static float world[16], view[16], proj[16], wv[16], wvp[16];
static int wvp_dirty = 1;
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

void d3d_render_state(uint32_t state, uint32_t value)
{
    defaults();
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
    wvp_dirty = 1;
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
    wvp_dirty = 1;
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

/* ---- lighting (Direct3D 3, the fixed function's diffuse part) ----
 * Kept as the game sets it: D3DMATERIAL by handle (SetLightState 1 picks
 * one), D3DLIGHT2 by light object, each viewport's lights (AddLight), the
 * ambient colour (SetLightState 2). Only vertices with a normal and no
 * colour of their own are lit (the arcade's start-line marshal, FVF 0x112). */
#define MAX_MATS 256
#define MAX_LIGHTS 16
static struct { uint32_t obj; float diffuse[4], ambient[4], emissive[4]; } mats[MAX_MATS];   /* by object */
static uint32_t handle_mat[MAX_MATS];   /* material handle -> object */
static struct { uint32_t obj, type, active; float color[3], dir[3]; } lights[MAX_LIGHTS];
static struct { uint32_t vp, light[8]; } vp_lights[8];
static uint32_t material_handle, ambient_rgb;

static float lfbits(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

void d3d_material(uint32_t mat, const uint32_t *m)
{
    int k = -1;
    for (int i = 0; i < MAX_MATS && k < 0; i++)
        if (mats[i].obj == mat || !mats[i].obj)
            k = i;
    if (k < 0) {
        once("more than 256 materials: one ignored");
        return;
    }
    mats[k].obj = mat;
    for (int c = 0; c < 4; c++) {
        mats[k].diffuse[c] = lfbits(m[1 + c]);
        mats[k].ambient[c] = lfbits(m[5 + c]);
        mats[k].emissive[c] = lfbits(m[13 + c]);
    }
}

void d3d_material_handle(uint32_t handle, uint32_t mat)
{
    if (handle < MAX_MATS)
        handle_mat[handle] = mat;
}

void d3d_light(uint32_t light, const uint32_t *l)
{
    int k = -1;
    for (int i = 0; i < MAX_LIGHTS && k < 0; i++)
        if (lights[i].obj == light || !lights[i].obj)
            k = i;
    if (k < 0) {
        once("more than 16 lights: one ignored");
        return;
    }
    lights[k].obj = light;
    lights[k].type = l[1];
    for (int c = 0; c < 3; c++)
        lights[k].color[c] = lfbits(l[2 + c]), lights[k].dir[c] = lfbits(l[9 + c]);
    lights[k].active = (l[19] & 1) != 0;                /* D3DLIGHT_ACTIVE */
    if (l[1] != 3)
        once("a light other than directional: ignored");
}

void d3d_viewport_light(uint32_t vp, uint32_t light, int add)
{
    int v = -1;
    for (int i = 0; i < 8 && v < 0; i++)
        if (vp_lights[i].vp == vp || (!vp_lights[i].vp && add))
            v = i;
    if (v < 0)
        return;
    vp_lights[v].vp = vp;
    for (int i = 0; i < 8; i++) {
        if (!add && vp_lights[v].light[i] == light)
            vp_lights[v].light[i] = 0;
        else if (add && !vp_lights[v].light[i]) {
            vp_lights[v].light[i] = light;
            return;
        }
    }
}

void d3d_light_state(uint32_t state, uint32_t value)
{
    if (state == 1)
        material_handle = value;
    else if (state == 2)
        ambient_rgb = value;
}

/* the colour of a vertex with normal n (model space): emissive + ambient x
 * the material's ambient + each active directional light's colour x the
 * material's diffuse x max(0, N.L), N in world space (the world matrix's
 * rotation; not normalised, as Direct3D 3), L the light's direction
 * reversed, normalised; each channel clamped; alpha the material's diffuse */
/* What lighting reads, copied when a draw is recorded (the transform may run
 * later, on the render thread: hal_gfx_job): the material's colours, the
 * ambient light, and the active directional lights of the current viewport
 * in the order they are summed. A light is its colour then its direction,
 * and the lights come last: a job copies only the first n (d3d_draw). */
#define JOB_LIGHTS 64
typedef struct {
    float md[4], ma[4], me[4];
    uint32_t ambient_rgb, n;
    float l[JOB_LIGHTS][6];             /* colour r g b, direction x y z */
} lightset;

static void lights_now(lightset *L)
{
    static const float zero[4];
    const float *md = zero, *ma = zero, *me = zero;
    uint32_t mo = material_handle < MAX_MATS ? handle_mat[material_handle] : 0;
    for (int i = 0; mo && i < MAX_MATS; i++)
        if (mats[i].obj == mo) {
            md = mats[i].diffuse, ma = mats[i].ambient, me = mats[i].emissive;
            break;
        }
    if (!mo)
        once("lit vertices with no material: black");
    memcpy(L->md, md, sizeof L->md);
    memcpy(L->ma, ma, sizeof L->ma);
    memcpy(L->me, me, sizeof L->me);
    L->ambient_rgb = ambient_rgb;
    L->n = 0;
    for (int v = 0; v < 8; v++) {
        if (vp_lights[v].vp != cur_vp)
            continue;
        for (int i = 0; i < 8; i++) {
            uint32_t lo = vp_lights[v].light[i];
            for (int k = 0; lo && k < MAX_LIGHTS; k++) {
                if (lights[k].obj != lo || !lights[k].active || lights[k].type != 3)
                    continue;
                if (L->n == JOB_LIGHTS) {
                    once("more than 64 lights on a draw: the rest left out");
                    continue;
                }
                memcpy(L->l[L->n], lights[k].color, 3 * sizeof(float));
                memcpy(L->l[L->n] + 3, lights[k].dir, 3 * sizeof(float));
                L->n++;
            }
        }
    }
}

/* the colour of a vertex with normal n (model space): emissive + ambient x
 * the material's ambient + each active directional light's colour x the
 * material's diffuse x max(0, N.L), clamped; alpha the diffuse's (D3D3) */
static uint32_t lit(const float *n, const float *world, const lightset *L)
{
    float nw[3], c[3];
    for (int j = 0; j < 3; j++)
        nw[j] = n[0] * world[j] + n[1] * world[4 + j] + n[2] * world[8 + j];
    for (int k = 0; k < 3; k++)
        c[k] = L->me[k] + (float)(L->ambient_rgb >> (16 - 8 * k) & 255) / 255.0f * L->ma[k];
    for (uint32_t i = 0; i < L->n; i++) {
        const float *d = L->l[i] + 3;
        float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len <= 0)
            continue;
        float ndotl = -(nw[0] * d[0] + nw[1] * d[1] + nw[2] * d[2]) / len;
        if (ndotl > 0)
            for (int ch = 0; ch < 3; ch++)
                c[ch] += L->l[i][ch] * L->md[ch] * ndotl;
    }
    uint32_t out = 0;
    for (int k = 0; k < 3; k++) {
        float x = c[k] < 0 ? 0 : c[k] > 1 ? 1 : c[k];
        out |= (uint32_t)(x * 255.0f + 0.5f) << (16 - 8 * k);
    }
    float a = L->md[3] < 0 ? 0 : L->md[3] > 1 ? 1 : L->md[3];
    return out | (uint32_t)(a * 255.0f + 0.5f) << 24;
}

void d3d_texture(uint32_t surface)
{
    cur_tex = surface;
}

void d3d_texture_handle(uint32_t handle, uint32_t surface)
{
    if (handle < MAX_HANDLES)
        handle_surf[handle] = surface;
}

static void mul(const float *a, const float *b, float *r)       /* r = a x b, 4x4 row-major */
{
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

/* ---- pixel conversions ----
 * The same values as d3d_channel / d3d_pack (d3d_math.h), per pixel without
 * their bit counting: a table of the 65 536 values for a 16-bit format
 * (built once per format with d3d_channel), and XRGB 8888 (the back buffer,
 * locked every frame) by its bytes: an 8-bit channel is itself both ways. */
static int xrgb8888(uint32_t rm, uint32_t gm, uint32_t bm)
{
    return rm == 0xff0000u && gm == 0xff00u && bm == 0xffu;
}

/* a cache of four tables; each converting job has its own (tex_job, write_job),
 * both on the render thread when the platform has one */
typedef struct { struct { uint32_t m[4]; uint32_t *rgba; } e[4]; int next; } lut_cache;

static const uint32_t *lut16_in(lut_cache *c, uint32_t rm, uint32_t gm, uint32_t bm, uint32_t am)
{
    for (int i = 0; i < 4; i++)
        if (c->e[i].rgba && c->e[i].m[0] == rm && c->e[i].m[1] == gm && c->e[i].m[2] == bm && c->e[i].m[3] == am)
            return c->e[i].rgba;
    int i = c->next++ & 3;
    uint32_t *l = c->e[i].rgba ? c->e[i].rgba : (uint32_t *)malloc(65536 * sizeof *l);
    if (!l)
        return NULL;
    for (uint32_t px = 0; px < 65536; px++)            /* bytes R, G, B, A in memory */
        l[px] = d3d_channel(px, rm) | d3d_channel(px, gm) << 8 | d3d_channel(px, bm) << 16 | d3d_channel(px, am) << 24;
    c->e[i].m[0] = rm, c->e[i].m[1] = gm, c->e[i].m[2] = bm, c->e[i].m[3] = am, c->e[i].rgba = l;
    return l;
}

/* ---- textures ---- */
/* A texture's texels converted to RGBA8 and uploaded where the picture calls
 * are carried out (hal_gfx_job: the render thread when the platform has one,
 * in order with the draws; else now): the game's thread gives out the id and
 * copies the raw rows. The conversion is the one it did itself before
 * (2026-11-03), with the render thread's own 16-bit tables. */
typedef struct { int32_t id; uint32_t w, h, bpp, pitch, rm, gm, bm, am, ck, lo, hi; } tex_hdr;

static void tex_job(const void *data)
{
    /* the RGBA8 texels, grown to the largest texture seen (was a fixed 16 MB
     * array for the 2048x2048 limit: memory the Vita's game never uses) */
    static uint8_t *rgba;
    static size_t rgba_cap;
    static lut_cache luts;
    const tex_hdr *j = (const tex_hdr *)data;
    size_t need = (size_t)j->w * j->h * 4;
    if (need > rgba_cap) {
        free(rgba);
        rgba = (uint8_t *)malloc(need);
        rgba_cap = rgba ? need : 0;
        if (!rgba) {
            fprintf(stderr, "[d3d] out of memory for a %ux%u texture: not uploaded\n", (unsigned)j->w, (unsigned)j->h);
            return;
        }
    }
    const uint8_t *mem = (const uint8_t *)(j + 1);
    const uint32_t w = j->w, h = j->h, bpp = j->bpp, pitch = j->pitch, ck = j->ck, lo = j->lo, hi = j->hi;
    const uint32_t rm = j->rm, gm = j->gm, bm = j->bm, am = j->am;
    const uint32_t *l = bpp == 2 ? lut16_in(&luts, rm, gm, bm, am) : NULL;
    for (uint32_t y = 0; l && y < h; y++) {
        const uint16_t *row = (const uint16_t *)(mem + y * pitch);
        uint32_t *o = (uint32_t *)rgba + y * w;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = row[x];
            o[x] = ck && px >= lo && px <= hi ? 0 : l[px];
        }
    }
    for (uint32_t y = 0; !l && y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *p = mem + y * pitch + x * bpp;
            uint32_t px = bpp == 2 ? (uint32_t)(p[0] | p[1] << 8) : (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24);
            uint8_t *o = rgba + 4 * (y * w + x);
            if (ck && px >= lo && px <= hi) {
                o[0] = o[1] = o[2] = o[3] = 0;
                continue;
            }
            o[0] = (uint8_t)d3d_channel(px, rm);
            o[1] = (uint8_t)d3d_channel(px, gm);
            o[2] = (uint8_t)d3d_channel(px, bm);
            o[3] = (uint8_t)d3d_channel(px, am);
        }
    hal_gfx_texture(j->id, (int)w, (int)h, rgba);
}

static int upload(uint32_t s)
{
    uint32_t w = MEM32(s + S_W), h = MEM32(s + S_H), bpp = MEM32(s + S_BPP), pitch = MEM32(s + S_PITCH);
    const uint8_t *mem = (const uint8_t *)hle_ptr(MEM32(s + S_MEM));
    if (!w || !h || w > 2048 || h > 2048 || !mem || (bpp != 2 && bpp != 4))
        return 0;
#ifdef SR2_FAST_INACCURACY
    if (!MEM32(s + S_HAL))
        fz_reset();                             /* a texture made: a stage load, the frozen scenery forgotten */
#endif
    int id = hal_gfx_texture_id((int)MEM32(s + S_HAL));
    MEM32(s + S_HAL) = (uint32_t)id;
    if (id > 0) {
        PROF_BEGIN(t_up);
        size_t n = (size_t)pitch * (h - 1) + (size_t)w * bpp;   /* the rows' bytes, the last one's without its pad */
        tex_hdr *j = (tex_hdr *)hal_gfx_job_space(tex_job, sizeof *j + n);
        WORK_ADD(WK_TEX_UPLOADS, 1);
        WORK_ADD(WK_TEX_BYTES, n);
        j->id = id, j->w = w, j->h = h, j->bpp = bpp, j->pitch = pitch;
        j->rm = MEM32(s + S_RMASK), j->gm = MEM32(s + S_RMASK + 4), j->bm = MEM32(s + S_RMASK + 8), j->am = MEM32(s + S_RMASK + 12);
        j->ck = MEM32(s + S_CK), j->lo = MEM32(s + S_CK_LO), j->hi = MEM32(s + S_CK_HI);
        memcpy(j + 1, mem, n);
        hal_gfx_job_done();
        PROF_END(PROF_B_TEXUP, t_up);
    }
    PROF_TEXTURE((int)w, (int)h);
    MEM32(s + S_DIRTY) = 0;
    return (int)MEM32(s + S_HAL);
}

/* A texture written for the first time is sent at the end of its frame
 * (d3d_present), not at its first draw (2026-11-05). The game writes a
 * stage's textures in the last frames of its loading screen, then the
 * target's loadhold patch keeps that screen up for 3 s: sent at the present,
 * they are converted and uploaded by the render thread during that wait; at
 * the first draw they all fell on the race's first frame, which on the Vita
 * came up late with the countdown's « 3 » already playing. A texture drawn
 * before the present is sent at that draw, as before; one written again
 * after it is sent again at its next draw (S_DIRTY), as before. Measured on
 * Linux over the arcade scenario: the textures alive at once 9.1 MB sent at
 * the draw, 9.4 MB sent at the first write (each write: 471 uploads against
 * 249, the stage's textures written several times; one per frame here). */
#define PENDING_MAX 1024
static uint32_t pending[PENDING_MAX];
static int npending;

static void pending_add(uint32_t s)
{
    for (int i = 0; i < npending; i++)
        if (pending[i] == s)
            return;
    if (npending < PENDING_MAX)
        pending[npending++] = s;
}

static void pending_drop(uint32_t s)
{
    for (int i = 0; i < npending; i++)
        if (pending[i] == s) {
            pending[i] = pending[--npending];
            return;
        }
}

static void pending_send(void)
{
    for (int i = 0; i < npending; i++) {
        uint32_t s = pending[i];
        if (!MEM32(s + S_HAL) && MEM32(s + S_DIRTY))
            upload(s);
    }
    npending = 0;
}

/* the render target (the back buffer the device draws into) is the
 * platform's: a Lock reads it into the surface's memory at the surface's
 * format, an Unlock writes the memory back (the game puts its 2D
 * backgrounds there every frame: Title, MGLBackground) */
static uint8_t *target;
static size_t target_size;

/* Two shortcuts that give the same bytes (the Title's frame: Clear, Lock,
 * the background put back, Unlock, then the draws):
 * - since a colour clear of the whole target and nothing drawn or written
 *   after it, the target holds the clear colour, RGBA8 exactly as glClear
 *   stores it: a Lock fills with it instead of reading the GPU back (a wait
 *   for the render thread and glReadPixels; 156 ms a frame on the Vita);
 * - an Unlock whose memory equals the last one written, at the same size
 *   and format, draws the last upload again (hal_gfx_write(NULL)) instead of
 *   converting and uploading it again. */
static struct { int on; uint32_t w, h; uint8_t rgba[4]; } cleared;
static struct { int on; uint32_t w, h, pitch, bpp, rm, gm, bm; size_t n; uint8_t *mem; } written;

static void target_drawn(void)              /* the target changed by a draw, a write or a resize */
{
    cleared.on = 0;
}

void d3d_target_resized(void)
{
    cleared.on = 0;
    written.on = 0;
}

static int is_target(uint32_t s)
{
    if (!(MEM32(s + S_CAPS) & DDSCAPS_3DDEVICE) || MEM32(s + S_W) != HAL_GFX_W || MEM32(s + S_H) != HAL_GFX_H)
        return 0;
    size_t need = (size_t)HAL_GFX_W * HAL_GFX_H * 4;
    if (target_size < need) {
        free(target);
        target = malloc(need);
        target_size = target ? need : 0;
    }
    return target != NULL;
}

void d3d_surface_locked(uint32_t s)
{
    if (!is_target(s) || hal_gfx_ready() || PROF_ABL(PROF_ABL_NOREADBACK))
        return;
    uint32_t bpp = MEM32(s + S_BPP), pitch = MEM32(s + S_PITCH);
    uint32_t rm = MEM32(s + S_RMASK), gm = MEM32(s + S_RMASK + 4), bm = MEM32(s + S_RMASK + 8);
    uint8_t *mem = (uint8_t *)hle_ptr(MEM32(s + S_MEM));
    if (cleared.on && cleared.w == HAL_GFX_W && cleared.h == HAL_GFX_H) {
        /* one colour: its pixel in the surface's format once, then the rows
         * filled with it (the conversion below gives every pixel that value) */
        const uint8_t *c = cleared.rgba;
        uint32_t px = bpp == 4 && xrgb8888(rm, gm, bm) ? (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]
                                                       : d3d_pack(c[0], rm) | d3d_pack(c[1], gm) | d3d_pack(c[2], bm);
        once("a Lock of the target just cleared: filled with the clear colour, not read back");
        /* the first row pixel by pixel, the others copies of it: a memcpy of
         * bpp bytes a pixel cost ~5 ms a title frame at 960x544 on the Vita
         * (console log of 2026-11-04, « conv ») */
        PROF_BEGIN(t_fill);
        if (bpp == 2) {
            const uint16_t p16 = (uint16_t)px;
            for (uint32_t x = 0; x < HAL_GFX_W; x++)
                memcpy(mem + 2 * x, &p16, 2);
        } else
            for (uint32_t x = 0; x < HAL_GFX_W; x++)
                memcpy(mem + x * bpp, &px, bpp);
        for (uint32_t y = 1; y < HAL_GFX_H; y++)
            memcpy(mem + y * pitch, mem, (size_t)HAL_GFX_W * bpp);
        PROF_END(PROF_B_CONV, t_fill);
        return;
    } else {
        if (hal_gfx_direct()) {                 /* drawn on the display (multisampled): not read back */
            once("a Lock of the target: not read back (the picture is drawn on the display, msaa)");
            return;
        }
        /* SR2_LOCKLOG=1 (a diagnostic): each read back, its present and the
         * guest function that locked the target */
        static int lock_log = -1;
        static uint32_t reads;
        if (lock_log < 0)
            lock_log = getenv("SR2_LOCKLOG") != NULL;
        if (lock_log) {
            extern uint32_t g_cur_func;
            fprintf(stderr, "[lock] read back #%u at present %u, locked by guest 0x%08x\n", ++reads, presents, g_cur_func);
        }
        PROF_BEGIN(t_read);
        hal_gfx_read(target);
        PROF_END(PROF_B_READ, t_read);
    }
    PROF_BEGIN(t_conv);
    if (bpp == 4 && xrgb8888(rm, gm, bm))
        for (uint32_t y = 0; y < HAL_GFX_H; y++) {
            const uint8_t *c = target + 4 * y * HAL_GFX_W;
            uint8_t *o = mem + y * pitch;
            for (uint32_t x = 0; x < HAL_GFX_W; x++, c += 4, o += 4)
                o[0] = c[2], o[1] = c[1], o[2] = c[0], o[3] = 0;
        }
    else {
        uint32_t pr[256], pg[256], pb[256];
        for (uint32_t v = 0; v < 256; v++)
            pr[v] = d3d_pack(v, rm), pg[v] = d3d_pack(v, gm), pb[v] = d3d_pack(v, bm);
        for (uint32_t y = 0; y < HAL_GFX_H; y++)
            for (uint32_t x = 0; x < HAL_GFX_W; x++) {
                const uint8_t *c = target + 4 * (y * HAL_GFX_W + x);
                uint32_t px = pr[c[0]] | pg[c[1]] | pb[c[2]];
                memcpy(mem + y * pitch + x * bpp, &px, bpp);
            }
    }
    PROF_END(PROF_B_CONV, t_conv);
}

/* The target written by the game (an Unlock of the back buffer), converted to
 * RGBA8 and uploaded where the picture calls are carried out (hal_gfx_job: on
 * the render thread when the platform has one, a frame late as the draws;
 * else now): the game's thread only copies the rows. The conversion is the
 * one it did itself before (2026-11-03), with the render thread's own tables. */
typedef struct { uint32_t w, h, pitch, bpp, rm, gm, bm, pad; } write_hdr;

static void write_job(const void *data)
{
    static lut_cache luts;
    static uint8_t *out;
    static size_t cap;
    const write_hdr *j = (const write_hdr *)data;
    const uint8_t *mem = (const uint8_t *)(j + 1);
    const uint32_t W = j->w, H = j->h, pitch = j->pitch, bpp = j->bpp, rm = j->rm, gm = j->gm, bm = j->bm;
    size_t need = (size_t)W * H * 4;
    if (cap < need) {
        free(out);
        out = (uint8_t *)malloc(need);
        cap = out ? need : 0;
    }
    if (!out)
        return;
    const uint32_t *l = bpp == 2 ? lut16_in(&luts, rm, gm, bm, 0) : NULL;
    int fast = bpp == 4 && xrgb8888(rm, gm, bm);
    for (uint32_t y = 0; fast && y < H; y++) {
        const uint8_t *c = mem + y * pitch;
        uint8_t *o = out + 4 * y * W;
        for (uint32_t x = 0; x < W; x++, c += 4, o += 4)
            o[0] = c[2], o[1] = c[1], o[2] = c[0], o[3] = 255;
    }
    for (uint32_t y = 0; l && y < H; y++) {
        const uint16_t *row = (const uint16_t *)(mem + y * pitch);
        uint32_t *o = (uint32_t *)out + y * W;
        for (uint32_t x = 0; x < W; x++)
            o[x] = l[row[x]] | 0xff000000u;
    }
    for (uint32_t y = 0; !fast && !l && y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            uint32_t px = 0;
            memcpy(&px, mem + y * pitch + x * bpp, bpp);
            uint8_t *o = out + 4 * (y * W + x);
            o[0] = (uint8_t)d3d_channel(px, rm);
            o[1] = (uint8_t)d3d_channel(px, gm);
            o[2] = (uint8_t)d3d_channel(px, bm);
            o[3] = 255;
        }
    hal_gfx_write(out);
}

/* The .bg pictures drawn natively (rules.md « Graphics that give up
 * authenticity », docs/design.md D14; only the fast-inaccuracy builds call
 * d3d_native_bg, from sr2-patcher's bgrow skipped: src/hle/gfx_native.h).
 * sr2-patcher draws a 640x480 picture into a locked back buffer of another
 * size by composing it on the CPU at the picture's scale (the picture in the
 * middle, side areas carrying a sliver of it, bands of its first and last
 * rows) into a surface that one Blt then stretches over the screen, every
 * frame: here the CPU, three passes over the screen's pixels and an upload of
 * the whole target. Instead the same composite, by the patcher's own
 * description (its asm/README.md and docs/WIDESCREEN.md « The .bg
 * screens »), is made once per picture and screen size into a texture, and
 * drawn as one quad stretched over the target with linear filtering, at the
 * Unlock of the lock it was meant for; the lock's memory is left as the
 * clear filled it. At the picture's own size the texture is the picture and
 * the quad 1:1. */
#define NBG_DIM 0x66                            /* the blurred bars' brightness, in 256ths: two fifths */

static struct {
    int pending, tex;
    uint32_t w, h, stride, tw, th, cw, ch;
    int blurred;
    uint8_t *src;                               /* the picture's rows as last composed */
    size_t n;
} nbg;

static inline uint32_t nbg_rgba(uint32_t p)     /* 565 as bytes R, G, B, 255, the high bits repeated */
{
    const uint32_t r = (p >> 11) & 0x1f, g = (p >> 5) & 0x3f, b = p & 0x1f;
    const uint32_t R = r << 3 | r >> 2, G = g << 2 | g >> 4, B = b << 3 | b >> 2;
    return R | G << 8 | B << 16 | 0xffu << 24;
}

/* the sliver [first, first + n) of a row as its bar shows it: blurred (each
 * column the box mean of the columns `reach` either side within the sliver,
 * dimmed) or the picture's corner pixel throughout; 565 into out */
static void nbg_sliver(const uint16_t *row, uint16_t corner, uint32_t first, uint32_t n, uint32_t reach,
                       int blurred, uint16_t *out)
{
    if (!blurred) {
        for (uint32_t i = 0; i < n; i++)
            out[i] = corner;
        return;
    }
    const int32_t lo = (int32_t)first, hi = (int32_t)(first + n) - 1;
    uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
    for (int32_t c = lo; c <= hi && c <= lo + (int32_t)reach; c++)
        sr += row[c] >> 11, sg += (row[c] >> 5) & 63, sb += row[c] & 31, cnt++;
    for (int32_t c = lo; c <= hi; c++) {
        const uint32_t r = sr / cnt * NBG_DIM >> 8, g = sg / cnt * NBG_DIM >> 8, b = sb / cnt * NBG_DIM >> 8;
        out[c - lo] = (uint16_t)(r << 11 | g << 5 | b);
        const int32_t o = c - (int32_t)reach, in = c + (int32_t)reach + 1;
        if (o >= lo)
            sr -= row[o] >> 11, sg -= (row[o] >> 5) & 63, sb -= row[o] & 31, cnt--;
        if (in <= hi)
            sr += row[in] >> 11, sg += (row[in] >> 5) & 63, sb += row[in] & 31, cnt++;
    }
}

typedef struct { int id; uint32_t w, h, pad; } nbg_hdr;

static void nbg_tex_job(const void *data)
{
    const nbg_hdr *j = (const nbg_hdr *)data;
    hal_gfx_texture(j->id, (int)j->w, (int)j->h, (const uint8_t *)(j + 1));
}

/* the composite of the picture for a W x H target, uploaded as nbg.tex */
static void nbg_compose(const uint8_t *src, uint32_t w, uint32_t h, uint32_t stride, uint32_t W, uint32_t H, int blurred)
{
    uint32_t dw, dh;                            /* the drawn size: the largest of the picture's aspect that fits */
    if ((uint64_t)W * h > (uint64_t)H * w)
        dw = (uint32_t)((uint64_t)H * w / h), dh = H;
    else
        dw = W, dh = (uint32_t)((uint64_t)W * h / w);
    const uint32_t side = (W - dw) / 2 * w / dw, band = (H - dh) / 2 * h / dh;
    uint32_t sl = (uint32_t)((uint64_t)(W - dw) * w / (2 * W)) + 2;    /* the sliver a side area shows */
    if (sl > w)
        sl = w;
    const uint32_t step = (uint32_t)(((uint64_t)dw << 16) / W), reach = w >> 6 ? w >> 6 : 1;
    const uint32_t cw = w + 2 * side, ch = h + 2 * band;
    if (cw > 4096 || ch > 4096)
        return;
    int id = hal_gfx_texture_id(nbg.tex);
    if (id <= 0)
        return;
    nbg.tex = id;
    nbg_hdr *j = (nbg_hdr *)hal_gfx_job_space(nbg_tex_job, sizeof *j + (size_t)cw * ch * 4);
    j->id = id, j->w = cw, j->h = ch;
    uint32_t *out = (uint32_t *)(j + 1);
    uint16_t *row = (uint16_t *)malloc((size_t)w * 2), *sliv = (uint16_t *)malloc((size_t)sl * 2 + 2);
    uint16_t corner;
    memcpy(&corner, src, 2);
    for (uint32_t y = 0; row && sliv && y < h; y++) {
        memcpy(row, src + (size_t)y * stride, (size_t)w * 2);
        uint32_t *o = out + (size_t)(y + band) * cw;
        if (side) {
            nbg_sliver(row, corner, 0, sl, reach, blurred, sliv);
            for (uint32_t i = 0, f = 0; i < side; i++, f += step)
                o[i] = nbg_rgba(sliv[f >> 16 < sl ? f >> 16 : sl - 1]);
        }
        for (uint32_t x = 0; x < w; x++)
            o[side + x] = nbg_rgba(row[x]);
        if (side) {
            nbg_sliver(row, corner, w - sl, sl, reach, blurred, sliv);
            for (uint32_t i = 0, f = 0; i < side; i++, f += step)
                o[side + w + i] = nbg_rgba(sliv[f >> 16 < sl ? f >> 16 : sl - 1]);
        }
    }
    for (uint32_t y = 0; y < band; y++) {       /* the bands: the first composed row above, the last below */
        memcpy(out + (size_t)y * cw, out + (size_t)band * cw, (size_t)cw * 4);
        memcpy(out + (size_t)(band + h + y) * cw, out + (size_t)(band + h - 1) * cw, (size_t)cw * 4);
    }
    free(row);
    free(sliv);
    hal_gfx_job_done();
    nbg.cw = cw, nbg.ch = ch;
}

void d3d_native_bg(uint32_t src, uint32_t w, uint32_t h, uint32_t stride, int blurred)
{
    hal_gfx_prewarm();                          /* a loading picture: the programs of a former start made now */
    if (hal_gfx_ready() || !w || !h || w > 2048 || h > 2048 || stride < 2 * w)
        return;
    const uint8_t *p = (const uint8_t *)hle_ptr(src);
    const size_t n = (size_t)stride * (h - 1) + (size_t)w * 2;
    once("a .bg picture drawn natively (fast-inaccuracy: sr2-patcher's bgrow skipped)");
    if (!(nbg.tex > 0 && nbg.w == w && nbg.h == h && nbg.stride == stride && nbg.tw == HAL_GFX_W && nbg.th == HAL_GFX_H &&
          nbg.blurred == blurred && nbg.n == n && !memcmp(nbg.src, p, n))) {
        if (nbg.n != n) {
            free(nbg.src);
            nbg.src = (uint8_t *)malloc(n);
            nbg.n = nbg.src ? n : 0;
            if (!nbg.src)
                return;
        }
        memcpy(nbg.src, p, n);
        nbg.w = w, nbg.h = h, nbg.stride = stride, nbg.tw = HAL_GFX_W, nbg.th = HAL_GFX_H, nbg.blurred = blurred;
        nbg_compose(nbg.src, w, h, stride, HAL_GFX_W, HAL_GFX_H, blurred);
    }
    nbg.pending = nbg.tex > 0;
}

/* the composite over the whole target, opaque, no depth */
static void nbg_draw(void)
{
    hal_draw_state st;
    memset(&st, 0, sizeof st);
    st.texture = nbg.tex;
    st.tex_linear_mag = st.tex_linear_min = 1;
    st.tex_blend = 1;                           /* decal: the texel */
    st.z_func = 8;                              /* D3DCMP_ALWAYS (no test anyway) */
    st.vp_w = (int)HAL_GFX_W, st.vp_h = (int)HAL_GFX_H;
    st.z_min = 0.0f, st.z_max = 1.0f;
    hal_vertex v[4];
    memset(v, 0, sizeof v);
    static const float P[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 1, 0 }, { -1, -1, 0, 1 }, { 1, -1, 1, 1 } };
    for (int i = 0; i < 4; i++) {
        v[i].x = P[i][0], v[i].y = P[i][1], v[i].z = 0.0f, v[i].w = 1.0f;
        v[i].u = P[i][2], v[i].v = P[i][3];
        v[i].diffuse = 0xffffffffu;
    }
    hal_gfx_draw(&st, HAL_TRIANGLE_STRIP, v, 4, NULL, 0);
}

void d3d_surface_written(uint32_t s)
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
                                           4 the same with new colours (8 bytes a vertex follow the header) */
    uint32_t fz_fade;                   /* a mesh exe 0x4810b0 recolours: its colours left out of the comparison */
    uint32_t fz_epoch;                  /* the stage the id belongs to (fz_reset) */
    uint32_t fz_v, fz_i;                /* their guest addresses, for the render thread's comparison */
    float vx, vy, vw, vh, clip[4];
    float wvp[16], wv[16], world[16];
    hal_draw_state s;
    lightset lights;                    /* last: only its used lights are copied (~1.5 KB a draw were) */
} draw_job;

#ifdef SR2_FAST_INACCURACY
/* The positions left to the vertex shader (owner, 2026-11-03: core 1 shows
 * in the frame now; « visually identical » allowed): the same arithmetic as
 * d3d_viewport_clip after the world x view x projection product, folded into
 * one matrix per draw, or d3d_tl_clip's scale and offset; the GPU's float
 * rounding instead of the CPU's, so pictures may differ in their last bits.
 * The vertices keep only their fields: no product, no division per vertex. */
static void shader_xform(const draw_job *j, hal_draw_state *s)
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
        const float *m = j->wvp + 4 * i;
        s->xr[i][0] = m[0] * a + m[3] * b;
        s->xr[i][1] = m[1] * d + m[3] * e;
        s->xr[i][2] = 2.0f * m[2] - m[3];
        s->xr[i][3] = m[3];
        s->xfog[i] = j->wv[4 * i + 2];
    }
}
#endif

/* Lighting deferred to where the draws run (src/hle/gfx_native.h,
 * d3d_defer_light; fast-inaccuracy builds only call it). The game's thread
 * keeps the range of guest memory the vertex loop left unlit and where it
 * copied it from (dl); the render thread keeps the lighting's inputs of the
 * latest such loop (lcur), sent in order with the draws (light_job). A draw
 * whose vertices lie in the range and still equal their source is lit in
 * its own copy, before anything reads it; any other draw is left alone. */
static struct { int on; uint32_t lo, hi, src, gen; } dl;
static struct {
    uint32_t gen;
    void (*fn)(const void *, uint8_t *);
    int (*to_gpu)(const void *, hal_light *);
    uint8_t *snap;
    size_t cap;
} lcur;
typedef struct {
    uint32_t gen, n;
    void (*fn)(const void *, uint8_t *);
    int (*to_gpu)(const void *, hal_light *);
} light_hdr;

static void light_job(const void *data)
{
    const light_hdr *h = (const light_hdr *)data;
    if (lcur.cap < h->n) {
        free(lcur.snap);
        lcur.snap = (uint8_t *)malloc(h->n);
        lcur.cap = lcur.snap ? h->n : 0;
    }
    if (!lcur.snap) {
        lcur.gen = 0;
        return;
    }
    memcpy(lcur.snap, h + 1, h->n);
    lcur.gen = h->gen, lcur.fn = h->fn, lcur.to_gpu = h->to_gpu;
}

int d3d_defer_light(uint32_t lo, uint32_t hi, uint32_t src, void (*fn)(const void *snap, uint8_t *vertex),
                    int (*to_gpu)(const void *snap, hal_light *out), const void *snap, uint32_t n)
{
    dl.on = 0;
    if (hal_gfx_ready() || !fn || hi <= lo)
        return 0;
    once("vertices lit where the draws run (fast-inaccuracy: MGameGL's lighting deferred)");
    light_hdr *h = (light_hdr *)hal_gfx_job_space(light_job, sizeof *h + n);
    h->gen = ++dl.gen ? dl.gen : ++dl.gen, h->n = n, h->fn = fn, h->to_gpu = to_gpu;
    memcpy(h + 1, snap, n);
    hal_gfx_job_done();
    dl.on = 1, dl.lo = lo, dl.hi = hi, dl.src = src;
    return 1;
}

/* the deferred generation a draw of vbytes at verts may get, or 0: inside
 * the range; whether its vertices still equal their source is asked of
 * their copy in the job (light_still), one read of guest memory fewer */
static uint32_t light_of(uint32_t verts, size_t vbytes, uint32_t stride)
{
    if (!dl.on || stride != 32 || verts < dl.lo || verts + vbytes > dl.hi || ((verts - dl.lo) & 31))
        return 0;
    return dl.gen;
}
/* the job's copy of the vertices (made with no guest code run since the
 * draw's call: the same bytes) against their source */
static int light_still(const uint8_t *copy, uint32_t verts, size_t vbytes)
{
    PROF_BEGIN(t_lcmp);
    int same = !memcmp(copy, hle_ptr(dl.src + (verts - dl.lo)), vbytes);   /* else written since by someone else: as it is */
    PROF_END(PROF_B_LCMP, t_lcmp);
    return same;
}

#ifdef SR2_FAST_INACCURACY
/* the fast builds' vertices are their fields copied (the shader transforms):
 * one loop per vertex format, its tests and sizes constants, no call */
static inline __attribute__((always_inline)) void copy_fields(hal_vertex *o, const uint8_t *p, uint32_t nv, uint32_t stride,
                                                              int rhw, int diff, int spec, int tex, uint32_t od,
                                                              uint32_t os, uint32_t ot)
{
    for (uint32_t i = 0; i < nv; i++, p += stride, o++) {
        float q[4];
        memcpy(q, p, rhw ? 16 : 12);
        o->x = q[0], o->y = q[1], o->z = q[2], o->w = rhw ? q[3] : 1.0f;
        o->fog = 0;
        if (diff)
            memcpy(&o->diffuse, p + od, 4);
        else
            o->diffuse = 0xffffffffu;
        if (spec)
            memcpy(&o->specular, p + os, 4);
        else
            o->specular = 0;
        if (tex)
            memcpy(&o->u, p + ot, 8);
        else
            o->u = o->v = 0;
    }
}

/* `uv_clamp` (hal_option, 1 by default; owner, 2026-11-05): a draw whose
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
    case k: copy_fields(o, p, nv, stride, (k) & 8, (k) & 4, (k) & 2, (k) & 1, od, os, ot); break
static void copy_all(hal_vertex *o, const uint8_t *p, uint32_t nv, uint32_t stride, uint32_t fvf, uint32_t pos,
                     uint32_t od, uint32_t os, uint32_t ot)
{
    switch ((pos == 0x4) << 3 | !!(fvf & 0x40) << 2 | !!(fvf & 0x80) << 1 | !!((fvf >> 8) & 0xf)) {
        COPY_CASE(0); COPY_CASE(1); COPY_CASE(2); COPY_CASE(3); COPY_CASE(4); COPY_CASE(5); COPY_CASE(6); COPY_CASE(7);
        COPY_CASE(8); COPY_CASE(9); COPY_CASE(10); COPY_CASE(11); COPY_CASE(12); COPY_CASE(13); COPY_CASE(14); COPY_CASE(15);
    }
}
#undef COPY_CASE
#endif

/* The scenery frozen (fast-inaccuracy builds, the `freeze` option, on by
 * default; owner, 2026-11-05: « the scenery never changes »). MGameGL's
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
    shint.v0 = v0, shint.v1 = v1, shint.i0 = i0, shint.i1 = i1;
}

void d3d_fade_hint(uint32_t verts, uint32_t n);

#ifdef SR2_FAST_INACCURACY
#define FZ_IDS 8192u
#define FZ_TAB 16384u
typedef struct {
    uint32_t v, vb, i, ib, last;
    uint16_t id, seen;
    uint8_t used, mobile, lit;
    uint32_t cgen;                              /* the fade generation its frozen copy's colours are of */
    uint64_t h;                                 /* a lit mesh on probation: its source's hash at the last draw */
} fz_ent;

/* The fades (2026-11-06, the console's run4: exe 0x4810b0 recolours ~6 000
 * vertices a frame on the championship's first course; each such mesh was
 * found changed and never frozen again: the frozen draws fell from 170 to
 * 45-65 a frame and the bytes copied for the render thread tripled, lasting
 * after the fades). 0x4810b0's routine names each mesh it recolours
 * (d3d_fade_hint); such a mesh stays frozen: its draws after a fade carry
 * its colours (8 bytes a vertex, fz_mode 4) into the frozen copy, and the
 * render thread's comparison leaves its colours out. The game's thread only;
 * forgotten at a stage load. */
#define FZ_FADE 4096u
static struct { uint32_t v, n, gen; } fz_fade[FZ_FADE];

static uint32_t *fade_gen(uint32_t v, uint32_t vb, int add, uint32_t n)
{
    uint32_t k = (v * 2654435761u >> 11) & (FZ_FADE - 1);
    for (uint32_t p = 0; p < 32; p++, k = (k + 1) & (FZ_FADE - 1)) {
        if (fz_fade[k].v == v) {
            if (add)
                fz_fade[k].n = n, fz_fade[k].gen++;
            return vb <= fz_fade[k].n * 32u ? &fz_fade[k].gen : NULL;
        }
        if (!fz_fade[k].v) {
            if (!add)
                return NULL;
            fz_fade[k].v = v, fz_fade[k].n = n, fz_fade[k].gen = 1;
            return &fz_fade[k].gen;
        }
    }
    return NULL;                                /* crowded: such a mesh is found changed, as before */
}

/* the hash of a probation without the colours (bytes 16-23 of each 32-byte vertex) */
static uint64_t fz_hash_nocol(const uint8_t *p, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull ^ n;
    for (size_t o = 0; o + 32 <= n; o += 32) {
        uint64_t w[3];
        memcpy(&w[0], p + o, 8), memcpy(&w[1], p + o + 8, 8), memcpy(&w[2], p + o + 24, 8);
        for (int k = 0; k < 3; k++) {
            h = (h ^ w[k]) * 0x100000001b3ull;
            h ^= h >> 29;
        }
    }
    return h;
}

/* the same bytes but the colours? (the render thread's comparison of a faded mesh) */
static int same_nocol(const uint8_t *a, const uint8_t *b, size_t n)
{
    for (size_t o = 0; o + 32 <= n; o += 32)
        if (memcmp(a + o, b + o, 16) || memcmp(a + o + 24, b + o + 24, 8))
            return 0;
    return 1;
}

/* a lit mesh is frozen only after FZ_LIT_PROBATION draws whose source bytes
 * hashed the same each time (2026-11-05: lit meshes frozen after 3 draws,
 * arcade at 1280x720: 369 found changed later, each drawn one frame with its
 * former vertices, 3 568 pixels of one shot differing); one that changes on
 * probation is never frozen. Costs a hash of its bytes per draw, on probation only. */
#define FZ_LIT_PROBATION 30
static uint64_t fz_hash(const uint8_t *p, size_t n)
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
static fz_ent fz_tab[FZ_TAB];                   /* the game's thread */
static uint32_t fz_frame, fz_next = 1, fz_epoch = 1;
/* written by the render thread, read by the game's: the epoch (fz_reset's
 * count) of the mark, bit 15 when it is « no room », bit 14 when only the
 * colours differed (a faded mesh: its colours sent again); a mark of another epoch
 * is stale (the render thread is a frame late: it may mark an id of the stage
 * before after the game's thread gave the number to another mesh) */
static volatile uint16_t fz_dirty[FZ_IDS];
static struct {                                 /* the render thread */
    uint8_t *raw;
    uint32_t vb, ib, v, i;
} fz_store[FZ_IDS];
static size_t fz_bytes;
static struct { uint64_t frozen_b, copied_b, kept_b; uint32_t dirty, full, ids, banned; } fz_stat;

/* The lit meshes' sources (freeze_lit): an address seen with two sizes is a
 * buffer the game refills with several meshes (the console, 2026-11-05: dozens
 * at 0x03afcba0 in one frame), never frozen from then on; a model's own data
 * has one size per address. Forgotten at a stage load. */
#define FZ_SRC 8192u
static struct { uint32_t a, vb; uint8_t used, banned; } fz_src[FZ_SRC];

static int fz_src_banned(uint32_t a, uint32_t vb)
{
    uint32_t k = (a * 2654435761u >> 13) & (FZ_SRC - 1);
    for (uint32_t p = 0; p < 32; p++, k = (k + 1) & (FZ_SRC - 1)) {
        if (!fz_src[k].used) {
            fz_src[k].used = 1, fz_src[k].a = a, fz_src[k].vb = vb;
            return 0;
        }
        if (fz_src[k].a == a) {
            if (fz_src[k].vb != vb && !fz_src[k].banned)
                fz_src[k].banned = 1, fz_stat.banned++;
            return fz_src[k].banned;
        }
    }
    return 1;                                   /* the table crowded: not frozen */
}

static int freeze_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("freeze", 1) != 0;
    return on;
}

static void fz_reset_job(const void *data)       /* the render thread: every copy freed */
{
    (void)data;
    for (uint32_t k = 1; k < FZ_IDS; k++) {
        free(fz_store[k].raw);
        fz_store[k].raw = NULL;
    }
    fz_bytes = 0;
}

static void fz_reset(void)                       /* the game's thread: a stage load */
{
    if (fz_next == 1)
        return;
    memset(fz_tab, 0, sizeof fz_tab);
    memset(fz_src, 0, sizeof fz_src);
    memset(fz_fade, 0, sizeof fz_fade);
    fz_next = 1;
    fz_epoch = fz_epoch % 0x3FFFu + 1;
    const uint8_t none = 0;
    hal_gfx_job(fz_reset_job, &none, sizeof none);
}

/* the game's thread: what to do with this draw (fz_mode, fz_id) */
/* `freeze_lit` (hal_option, 1 by default; 2026-11-05, owner: the slow frames'
 * first lever): the lit meshes frozen too. MGameGL's lighting is deferred to
 * where the draw runs (d3d_defer_light): 0x1000cce0 copies each lit mesh's
 * vertices unlit from the model's own data into its output array, then the
 * draw takes them from there, every frame. Such a draw is keyed by its
 * source in the model (dl.src), whose bytes are what the output array holds,
 * and frozen as the pre-lit ones; the lighting is still done at each draw
 * (by the GPU, or by the CPU on a copy of the frozen vertices), so the
 * picture is the same. */
/* WARNING (2026-11-05, the owner's console): the source of a lit mesh is
 * not always the model's own data. In a race, dozens of different meshes (35
 * to 453 vertices) were found changed at one source address (0x03afcba0) in
 * the same frame: a buffer the game refills; a frozen copy was then drawn one
 * frame with vertices no longer its own (models and the crowd flickering,
 * 2 567 « found changed » in one session against 2-4 for the scenery alone).
 * Since then a source address seen with two sizes is banned (fz_src_banned);
 * with it, Linux: arcade at 1280x720 and champ10_1 shots identical to
 * freeze_lit=0, arcade 6 found changed (5 without), traces equal. On again by
 * default (owner, 2026-11-05). If models flicker again: `freeze_lit=0`, and
 * look at sr2.log's [freeze] « found changed » lines (several sizes at one
 * address means another refilled buffer the ban does not catch). */
static int freeze_lit_on(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("freeze_lit", 1) != 0;
    return on;
}

static void fz_decide(draw_job *j, uint32_t verts, uint32_t vb, uint32_t idx, uint32_t ib)
{
    j->fz_mode = j->fz_id = j->fz_fade = 0;
    j->fz_v = verts;
    if (!freeze_on())
        return;
    int lit_banned = 0;
    if (j->light) {
        if (!freeze_lit_on())
            return;
        verts = dl.src + (verts - dl.lo);       /* the model's vertices the output array's copy came from */
        j->fz_v = verts;
        lit_banned = fz_src_banned(verts, vb);
    } else if (!shint.v1 || verts < shint.v0 || verts + vb > shint.v1 || (ib && (idx < shint.i0 || idx + ib > shint.i1)))
        return;
    uint32_t k = (verts * 2654435761u ^ idx * 40503u ^ vb) & (FZ_TAB - 1);
    fz_ent *e = NULL, *spare = NULL;
    for (uint32_t p = 0; p < 16; p++, k = (k + 1) & (FZ_TAB - 1)) {
        fz_ent *t = &fz_tab[k];
        if (t->used && t->v == verts && t->vb == vb && t->i == idx && t->ib == ib) {
            e = t;
            break;
        }
        if (!spare && (!t->used || (!t->id && fz_frame - t->last > 120)))
            spare = t;
    }
    if (lit_banned) {                           /* a refilled buffer: copied at every draw, its frozen copy dropped */
        if (e)
            e->id = 0, e->mobile = 1;
        return;
    }
    if (!e) {
        if (!spare)
            return;
        memset(spare, 0, sizeof *spare);
        e = spare;
        e->used = 1, e->v = verts, e->vb = vb, e->i = idx, e->ib = ib;
    }
    e->last = fz_frame;
    if (e->mobile)
        return;
    const uint32_t *fg = j->stride == 32 ? fade_gen(verts, vb, 0, 0) : NULL;
    j->fz_fade = fg != NULL;
    const uint16_t mark = e->id ? fz_dirty[e->id] : 0;
    int marked = e->id && (mark & 0x3FFFu) == fz_epoch;
    if (marked && fg && (mark & 0x4000u)) {    /* a faded mesh's colours only: sent again, still frozen */
        fz_dirty[e->id] = 0;
        e->cgen = 0;
        marked = 0;
    }
    if (marked && (mark & 0x8000u)) {           /* no room for its copy: copied at every draw, as before */
        fz_stat.full++;
        e->id = 0, e->mobile = 1;
        return;
    }
    if (marked) {                               /* its bytes changed: not scenery, copied from now on */
        fz_stat.dirty++;
        e->id = 0, e->mobile = 1;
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
    if (e->id) {
        j->fz_mode = 2, j->fz_id = e->id;
        if (fg && e->cgen != *fg)
            j->fz_mode = 4, e->cgen = *fg;
        return;
    }
    if (j->light) {                             /* a lit mesh: on probation first */
        const uint64_t h = fg ? fz_hash_nocol((const uint8_t *)hle_ptr(verts), vb) : fz_hash((const uint8_t *)hle_ptr(verts), vb);
        if (e->seen && h != e->h) {
            e->mobile = 1;
            return;
        }
        e->h = h, e->lit = 1;
    }
    if (++e->seen >= (j->light ? FZ_LIT_PROBATION : 3) && fz_next < FZ_IDS) {
        e->id = (uint16_t)fz_next++;
        e->cgen = fg ? *fg : 0;
        j->fz_mode = 1, j->fz_id = e->id;
        fz_stat.ids++;
    }
}

/* the render thread: a draw's vertices and indices, from its job or its copy;
 * NULL when the frozen copy is missing (dropped: drawn by its next copy) */
static const uint8_t *fz_raw(const draw_job *j, const uint8_t *raw)
{
    static int budget = -1;
    if (budget < 0)
        budget = hal_option("freeze_kb", 8192);
    const size_t vb = (size_t)j->nv * j->stride, ib = (size_t)j->ni * 2;
    if (j->fz_mode == 1) {                      /* keep a copy (within the budget) */
        uint8_t *c = fz_bytes + vb + ib <= (size_t)budget * 1024 ? (uint8_t *)malloc(vb + ib) : NULL;
        if (!c) {
            fz_dirty[j->fz_id] = (uint16_t)(j->fz_epoch | 0x8000u);   /* no room: the game's thread copies it as before */
            return raw;
        }
        memcpy(c, raw, vb + ib);
        if (fz_store[j->fz_id].raw)
            fz_bytes -= fz_store[j->fz_id].vb + fz_store[j->fz_id].ib, free(fz_store[j->fz_id].raw);
        fz_store[j->fz_id].raw = c, fz_store[j->fz_id].vb = (uint32_t)vb, fz_store[j->fz_id].ib = (uint32_t)ib;
        fz_store[j->fz_id].v = j->fz_v, fz_store[j->fz_id].i = j->fz_i;
        fz_bytes += vb + ib;
        return raw;
    }
    uint8_t *c = fz_store[j->fz_id].raw;
    if (!c || fz_store[j->fz_id].vb != vb || fz_store[j->fz_id].ib != ib)
        return NULL;
    if (j->fz_mode == 4)                        /* a faded mesh's new colours into its copy */
        for (uint32_t k = 0; k < j->nv; k++)
            memcpy(c + (size_t)k * 32 + 16, raw + (size_t)k * 8, 8);
    /* still the game's bytes? (read while the game's thread may write them:
     * a difference seen by mistake only makes it copied again); a faded
     * mesh's colours left out (the game may have faded it again since) */
    if (j->fz_fade ? !same_nocol(c, hle_ptr(j->fz_v), vb) || (ib && memcmp(c + vb, hle_ptr(j->fz_i), ib))
                   : memcmp(c, hle_ptr(j->fz_v), vb) || (ib && memcmp(c + vb, hle_ptr(j->fz_i), ib))) {
        if (j->stride == 32 && !(ib && memcmp(c + vb, hle_ptr(j->fz_i), ib)) && same_nocol(c, hle_ptr(j->fz_v), vb)) {
            fz_dirty[j->fz_id] = (uint16_t)(j->fz_epoch | 0x4000u);   /* colours only: a faded mesh gets them again */
            return c;
        }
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
        fz_dirty[j->fz_id] = (uint16_t)j->fz_epoch;
    }
    return c;
}
#endif

/* exe 0x4810b0's routine: the n 32-byte vertices at verts were recoloured (the fades, above) */
void d3d_fade_hint(uint32_t verts, uint32_t n)
{
#ifdef SR2_FAST_INACCURACY
    if (freeze_on() && verts && n)
        (void)fade_gen(verts, 0, 1, n);
#else
    (void)verts, (void)n;
#endif
}

static void draw_run(const void *data)
{
    static hal_vertex vbuf[65536];
    const draw_job *j = data;
    const uint8_t *raw = (const uint8_t *)j + j->hdr;
#ifdef SR2_FAST_INACCURACY
    if (j->fz_mode) {
        raw = fz_raw(j, raw);
        if (!raw)
            return;
    }
#endif
    const uint16_t *idx = j->has_idx ? (const uint16_t *)(raw + (size_t)j->nv * j->stride) : NULL;
    uint32_t fvf = j->fvf, pos = j->pos;
#ifdef SR2_FAST_INACCURACY
    /* `light_shader` (hal_option; owner, 2026-11-05: the lighting as a shader,
     * to improve the picture a little): 1 the GPU lights each vertex, 2 the
     * point lights per pixel (the default: owner, 2026-11-05); 0 the CPU
     * here, as the game's arithmetic */
    static int gpu_light = -1;
    static hal_light glight;
    static float nrm_buf[65536 * 3];
    if (gpu_light < 0) {
        gpu_light = hal_option("light_shader", 2);
        if (gpu_light < 0 || gpu_light > 2)
            gpu_light = 0;
    }
    const int on_gpu = gpu_light && j->light && j->light == lcur.gen && pos == 0x2 && j->stride == 32 &&
                       (fvf & 0x40) && lcur.to_gpu && lcur.to_gpu(lcur.snap, &glight);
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
    PROF_BEGIN(t_xform);
    uint32_t off_diff = (pos == 0x2 ? 12 : 16) + (fvf & 0x10 ? 12 : 0) + (fvf & 0x20 ? 4 : 0);
    uint32_t off_spec = off_diff + (fvf & 0x40 ? 4 : 0), off_tex = off_spec + (fvf & 0x80 ? 4 : 0);
    /* the platform's vertex memory when it gives one (the Vita: the GPU's own,
     * no copy after this one), else ours */
#ifdef SR2_FAST_INACCURACY
    /* with the GPU's lighting, each vertex's normal (the unlit copy's +0xc)
     * follows the vertices in the same memory (one buffer on the Vita) */
    const int extra = on_gpu ? (int)(((size_t)j->nv * 3 * sizeof(float) + sizeof(hal_vertex) - 1) / sizeof(hal_vertex)) : 0;
    hal_vertex *v = hal_gfx_vertex_space((int)j->nv + extra);
    if (!v)
        v = vbuf;
    hal_draw_state st = j->s;
    shader_xform(j, &st);
    if (st.tex_wrap && st.texture > 0 && ((fvf >> 8) & 0xf) && uv_clamp_on() && uv_inside(raw + off_tex, j->nv, j->stride))
        st.tex_wrap = 0;
    if (on_gpu) {
        float *n = v == vbuf ? nrm_buf : (float *)(void *)(v + j->nv);
        for (uint32_t i = 0; i < j->nv; i++)
            memcpy(n + 3 * i, raw + (size_t)i * 32 + 0xc, 3 * sizeof(float));
        glight.mode = (uint8_t)gpu_light, glight.normals = n;
        st.light = &glight;
        once("vertex lighting by the GPU (light_shader)");
    }
#else
    hal_vertex *v = hal_gfx_vertex_space((int)j->nv);
    if (!v)
        v = vbuf;
#endif
#ifdef SR2_FAST_INACCURACY
    const hal_draw_state *ds = &st;
    if (!(fvf & 0x10) || (fvf & 0x40)) {        /* not lit by the device: the fields alone */
        copy_all(v, raw, j->nv, j->stride, fvf, pos, off_diff, off_spec, off_tex);
        goto drawn;
    }
#else
    const hal_draw_state *ds = &j->s;
#endif
    for (uint32_t i = 0; i < j->nv; i++) {
        const uint8_t *p = raw + (size_t)i * j->stride;
        float in[4];
        memcpy(in, p, (pos == 0x2 ? 3 : 4) * sizeof(float));
        hal_vertex *o = &v[i];
#ifdef SR2_FAST_INACCURACY
        o->x = in[0], o->y = in[1], o->z = in[2], o->w = pos == 0x2 ? 1.0f : in[3];
        o->fog = 0;                                     /* the shader's (hal.h, xform) */
#else
        if (pos == 0x4) {                               /* screen pixels and 1/w */
            float g[4];
            d3d_tl_clip(in, j->tw, j->th, g);
            o->x = g[0], o->y = g[1], o->z = g[2], o->w = g[3];
            o->fog = o->w;                              /* table fog: the eye distance, 1/rhw */
        } else {
            float c[4];
            for (int k = 0; k < 4; k++)
                c[k] = in[0] * j->wvp[k] + in[1] * j->wvp[4 + k] + in[2] * j->wvp[8 + k] + j->wvp[12 + k];
            float g[4];
            d3d_viewport_clip(c, j->vx, j->vy, j->vw, j->vh, j->clip, j->tw, j->th, g);
            o->x = g[0], o->y = g[1], o->z = g[2], o->w = g[3];
            /* table fog on the eye-space depth, as wined3d: w is that depth
             * only when the projection's _34 is 1 (the game's is 0.906 in a race) */
            o->fog = in[0] * j->wv[2] + in[1] * j->wv[6] + in[2] * j->wv[10] + j->wv[14];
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
    PROF_BEGIN(t_draw);
    hal_gfx_draw(ds, (int)j->prim, v, (int)j->nv, idx, (int)j->ni);
    PROF_END(PROF_B_DRAW, t_draw);
}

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

void d3d_draw(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni)
{
    static draw_job hdr;                        /* filled first: draw_state may make a job of its own */
    defaults();
    if (!nv || nv > 65536 || !verts || hal_gfx_ready())
        return;
    PROF_BEGIN(t_rec);
    WORK_ADD(WK_DRAWS, 1);
    WORK_ADD(WK_DRAW_VERTS, nv);
    uint32_t pos = fvf & 0xe, stride = fvf_size(fvf);
    if (pos != 0x2 && pos != 0x4) {
        once("a vertex format without XYZ or XYZRHW: not drawn");
        PROF_END(PROF_B_REC, t_rec);
        return;
    }
    if ((fvf & 0x10) && (fvf & 0x40))
        once("vertices with a normal and a colour: the colour used, not lit");
    size_t vbytes = (size_t)nv * stride, ibytes = idx ? (size_t)ni * 2 : 0;
    draw_job *j = &hdr;
    j->prim = prim, j->fvf = fvf, j->nv = nv, j->ni = idx ? ni : 0, j->stride = stride, j->pos = pos;
    j->has_idx = idx != 0, j->tw = HAL_GFX_W, j->th = HAL_GFX_H;
    j->light = light_of(verts, vbytes, stride);
    float minz, maxz;
    viewport_of(&j->vx, &j->vy, &j->vw, &j->vh, j->clip, &minz, &maxz);
    if (pos == 0x2 && wvp_dirty) {
        mul(world, view, wv);
        mul(wv, proj, wvp);
        wvp_dirty = 0;
    }
    memcpy(j->wvp, wvp, sizeof wvp);
    memcpy(j->wv, wv, sizeof wv);
    memcpy(j->world, world, sizeof world);
    if ((fvf & 0x10) && !(fvf & 0x40))
        lights_now(&j->lights);
    else
        j->lights.n = 0;
    PROF_END(PROF_B_REC, t_rec);
    draw_state(&j->s, pos == 0x4, j->vx, j->vy, j->vw, j->vh, minz, maxz);   /* uploads the texture if it changed */
    /* the header up to its last used light, then the vertices and indices
     * straight from guest memory into the job (one copy: no staging buffer
     * between them and the command list) */
    PROF_BEGIN(t_vcopy);
    const size_t head = offsetof(draw_job, lights) + offsetof(lightset, l) + (size_t)j->lights.n * sizeof j->lights.l[0];
    j->hdr = (uint32_t)head;
#ifdef SR2_FAST_INACCURACY
    fz_decide(j, verts, (uint32_t)vbytes, idx, (uint32_t)ibytes);   /* sets fz_v: the key's vertices */
    j->fz_i = idx, j->fz_epoch = fz_epoch;
    if (j->fz_mode == 3) {                      /* SR2_FZ_HIDE: not drawn */
        PROF_END(PROF_B_VCOPY, t_vcopy);
        return;
    }
    if (j->fz_mode == 4) {                      /* frozen, with a fade's new colours */
        uint8_t *fb = (uint8_t *)hal_gfx_job_space(draw_run, head + (size_t)nv * 8);
        memcpy(fb, j, head);
        const uint8_t *g = (const uint8_t *)hle_ptr(j->fz_v);
        for (uint32_t k = 0; k < nv; k++)
            memcpy(fb + head + (size_t)k * 8, g + (size_t)k * 32 + 16, 8);
        PROF_END(PROF_B_VCOPY, t_vcopy);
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
        PROF_END(PROF_B_VCOPY, t_vcopy);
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
    memcpy(buf + head, hle_ptr(verts), vbytes);
    if (ibytes)
        memcpy(buf + head + vbytes, hle_ptr(idx), ibytes);
    PROF_END(PROF_B_VCOPY, t_vcopy);
    if (j->light && !light_still(buf + head, verts, vbytes)) {
        const uint32_t none = 0;
        memcpy(buf + offsetof(draw_job, light), &none, sizeof none);
    }
    hal_gfx_job_done();
    if (vst.on)
        vstat_draw(fvf, verts, vbytes, idx, ibytes, j->light);
    target_drawn();
}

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

void d3d_present(void)
{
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
        fprintf(stderr, "[freeze] frame %u: a frame %.1f KB drawn frozen, %.1f KB copied to keep, %.1f KB copied | %u frozen so far (%u KB kept), %u found changed, %u without room, %u lit sources banned\n",
                fz_frame, fz_stat.frozen_b / 600.0 / 1024, fz_stat.kept_b / 600.0 / 1024, fz_stat.copied_b / 600.0 / 1024,
                fz_next - 1, (unsigned)(fz_bytes / 1024), fz_stat.dirty, fz_stat.full, fz_stat.banned);
        fz_stat.frozen_b = fz_stat.kept_b = fz_stat.copied_b = 0;
    }
#endif
    pending_send();
    hal_gfx_present();
    PROF_FRAME();
}
