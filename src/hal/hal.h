/* hal.h — what src/ asks of the platform (docs/design.md §5): src/ makes no
 * platform call, platform/<name>/ implements this. M3: the window and the
 * input; the picture comes with src/dx6 on OpenGL. */
#ifndef SR2_HAL_H
#define SR2_HAL_H
#include <stddef.h>
#include <stdint.h>

/* the window (640x480 logical) and the input devices; 0 on success. With no
 * display (SR2_HEADLESS=1, or none available) it still succeeds, headless */
int hal_init(const char *title);

/* the host's pending events: keys, pads plugged or unplugged, the window
 * closed. Called once per step and per presented frame. */
void hal_pump(void);

/* the player closed the window */
int hal_quit_requested(void);

/* the keyboard as DirectInput reads it: 256 bytes indexed by DIK_* scancode
 * (set 1, extended keys | 0x80), 0x80 when the key is down */
const uint8_t *hal_keyboard(void);

/* game pads, as DirectInput 5 joysticks: axes -32768..32767 (X, Y, Z, RX,
 * RY, RZ: left stick, triggers, right stick), buttons 0/1, the hat in
 * hundredths of a degree clockwise from up, or -1 when centred */
#define HAL_PAD_AXES 6
#define HAL_PAD_BUTTONS 16
typedef struct {
    int16_t axis[HAL_PAD_AXES];
    uint8_t button[HAL_PAD_BUTTONS];
    int32_t hat;
} hal_pad;
int hal_pad_count(void);
int hal_pad_state(int i, hal_pad *out);       /* 0 if pad i is gone */
const char *hal_pad_name(int i);

/* a switch of the platform's (the Vita: ux0:data/sr2/port/options.txt `name=0|1`;
 * Linux: the environment's SR2_OPT_<NAME>, upper case), or def */
int hal_option(const char *name, int def);

/* ---- the sound (M5): one stereo stream of signed 16-bit samples at
 * HAL_AUDIO_RATE. The platform calls mix from its own audio thread for each
 * block it needs (frames: stereo pairs). 0 on success; -1 when there is no
 * audio (then DirectSound answers as with no driver). */
#define HAL_AUDIO_RATE 44100
int hal_audio_open(void (*mix)(int16_t *out, int frames));

/* ---- the picture (design D11): what src/dx6 has decided, drawn as told.
 * One render target with a depth buffer, 640x480 unless the game's device
 * draws into another size (the patcher's widescreen: SR2.CFG [Display]
 * Resolution); the platform shows it scaled in its window at
 * hal_gfx_present. Vertices are in GL clip space (x, y, z in -w..w, y up),
 * already transformed by src/dx6, which owns the Direct3D semantics; the
 * platform rasterises, textures, fogs and blends. */
extern uint32_t hal_gfx_w, hal_gfx_h;
#define HAL_GFX_W hal_gfx_w
#define HAL_GFX_H hal_gfx_h
/* the render target at another size, its contents lost */
void hal_gfx_resize(uint32_t w, uint32_t h);

typedef struct {
    float x, y, z, w;
    uint32_t diffuse, specular;         /* Direct3D ARGB */
    float u, v;
    float fog;                          /* the fog distance (table fog) or factor (vertex fog) */
} hal_vertex;

enum { HAL_POINTS = 1, HAL_LINES, HAL_LINE_STRIP, HAL_TRIANGLES, HAL_TRIANGLE_STRIP, HAL_TRIANGLE_FAN };
enum { HAL_FOG_NONE, HAL_FOG_LINEAR, HAL_FOG_VERTEX };

typedef struct {
    int texture;                        /* 0: none */
    uint8_t tex_linear_mag, tex_linear_min, tex_wrap;
    uint8_t tex_blend;                  /* D3DTBLEND_*: 1 decal, 2 modulate, 3 decal alpha, 4 modulate alpha, 7 copy, 8 add */
    uint8_t colorkey;                   /* discard the texture's keyed texels */
    uint8_t blend, src_blend, dst_blend;    /* D3DBLEND_* */
    uint8_t z_test, z_write, z_func;    /* D3DCMP_* */
    uint8_t cull;                       /* 0 none, 1 clockwise, 2 counter-clockwise, on the screen (y down) */
    uint8_t specular, flat;
    uint8_t fog;                        /* HAL_FOG_* */
    uint32_t fog_color;
    float fog_start, fog_end;
    int vp_x, vp_y, vp_w, vp_h;         /* scissor, render-target pixels, y down */
    float z_min, z_max;
    /* who transforms the positions (SR2_FAST_INACCURACY: the vertex shader):
     * 0 the vertices are in GL clip space already, x..w and fog as given;
     * 1 x, y, z through the rows xr (x xr[0] + y xr[1] + z xr[2] + xr[3]),
     *   the fog distance x, y, z, 1 dotted with xfog;
     * 2 Direct3D's pretransformed pixels: (x xtl[0] + xtl[1], y xtl[2] +
     *   xtl[3], 2z - 1) times 1/w (w = rhw; 1 when it is 0), w and fog 1/rhw */
    uint8_t xform;
    float xr[4][4], xfog[4], xtl[4];
    const struct hal_light *light;      /* the colours made by the GPU (below), or NULL */
} hal_draw_state;

/* MGameGL's vertex lighting made by the GPU (fast-inaccuracy builds, the
 * `light_shader` option; src/hle/MGameGL/lighting.c's routines 0x1000c5f0 and
 * 0x1000c2d0 as uniforms), on a draw with xform 1 whose vertices carry
 * their normal apart. Colours on the game's 0..255 scale, in float (no
 * rounding to bytes between the two lightings).
 * The directional colour, per channel k (0 red, 1 green, 2 blue):
 *   v = (|dot(normal, dir) + q[0]| - q[1]) q[2];  c_k = max(v + base_k, minv_k)
 * then, with point lights (n > 0), p = x m[0] + y m[1] + z m[2] + m[3] and
 * the normal turned by m's rows 0-2 (rot_normal) or nfix; for each light i,
 * d = p - lp_i, d2 = |d|^2: lit when d2 < lr_i[0] and, for a cone (lf_i[0]),
 * dot(d, ld_i) > zero; weight w = k1 - lr_i[1] d2, times (zero - dot(d, n) /
 * |d|) when it faces (lf_i[1]; none when dot(d, n) >= zero); the colour gets
 * w lc_i (lf_i[2]), the second colour w lr_i[2] lc_i (lf_i[3]); each colour
 * that got some clamped to [lo, hi]. mode 1: all per vertex; 2: the point
 * lights per pixel (an enhancement: smoother than the game's). */
#define HAL_LIGHTS_MAX 8
typedef struct hal_light {
    uint8_t mode, rot_normal, n;
    float dir[4], q[4];                 /* q[3]: the colour's alpha, 0..1 */
    float base[4], minv[4], lo[4], hi[4];
    float m[4][4], nfix[4];
    float zero, k1;
    float lp[HAL_LIGHTS_MAX][4], ld[HAL_LIGHTS_MAX][4], lc[HAL_LIGHTS_MAX][4];
    float lr[HAL_LIGHTS_MAX][4], lf[HAL_LIGHTS_MAX][4];
    /* the first colours (2026-11-11, all MGameGL's kinds on the GPU): kind 0 the directional
     * colour above, the second colour 0; 1 that colour, and a second one, per channel k:
     *   s = (dot(normal, dir2) + dir2[3]) base2[3];  s_k = max(s + base2_k, minv2_k)
     * 2 the vertex's own colours (its diffuse and specular). The point lights then add to
     * them (the second colour too), each one that got some clamped. */
    uint8_t kind;
    float dir2[4], base2[4], minv2[4];
    const float *normals;               /* three floats a vertex, the draw's own */
} hal_light;

/* 0 on success; without a display the hal_gfx_* calls do nothing */
int hal_gfx_ready(void);
/* a texture of w x h RGBA8 texels (bytes R, G, B, A); keyed texels are (0, 0, 0, 0) */
int hal_gfx_texture(int id, int w, int h, const uint8_t *rgba);   /* id 0: a new one; returns the id */
void hal_gfx_texture_free(int id);
/* a texture's id given out (0: a new one) for a hal_gfx_texture made later by a
 * hal_gfx_job, which then carries out the upload where the picture calls are */
int hal_gfx_texture_id(int id);
/* clear a rectangle (y down): flags 1 colour, 2 depth */
void hal_gfx_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z);
void hal_gfx_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
/* from a job (hal_gfx_job), for its next hal_gfx_draw: room for nv vertices
 * where the platform reads them without copying them again (the Vita: the
 * GPU's memory), or NULL (fill a buffer of your own). Only the next draw may
 * use it, and it is written, never read back. */
hal_vertex *hal_gfx_vertex_space(int nv);
/* the render target's colour, 640x480 RGBA rows from the top: read, or replaced
 * (a Lock of the game's back buffer reads it, its Unlock writes it back) */
void hal_gfx_read(uint8_t *rgba);
/* NULL: the last pixels written, drawn again (unchanged since, and the size too) */
void hal_gfx_write(const uint8_t *rgba);
/* show the render target in the window */
void hal_gfx_present(void);
/* fn(a copy of data's size bytes) called where the picture calls are carried
 * out, in their order: on the platform's render thread if it has one (a frame
 * late), else now. src/dx6 hands it the work that only makes the picture (the
 * vertex transform), with what it reads copied; fn's own hal_gfx_* calls are
 * carried out at once. */
void hal_gfx_job(void (*fn)(const void *data), const void *data, size_t size);
/* the same, its data written in place (no copy of a large buffer): fill the
 * size bytes hal_gfx_job_space returns, then hal_gfx_job_done(); no other
 * hal_gfx_* call between the two */
void *hal_gfx_job_space(void (*fn)(const void *data), size_t size);
void hal_gfx_job_done(void);
/* A job in two halves (2026-11-11): prep(data, rec) where the platform prepares (a thread of its
 * own on core 2 when it has one, in the list's order), then issue(data, rec) where the picture
 * calls are made; rec is rec_size bytes for prep to fill. prep's vertices and indices come from
 * hal_gfx_prep_space / hal_gfx_prep_index, nv and ni their upper bounds. Fill the data, then
 * hal_gfx_job_done(). Without a preparing thread both halves run where hal_gfx_job's would. */
void *hal_gfx_job2_space(void (*prep)(const void *data, void *rec), void (*issue)(const void *data, const void *rec),
                         size_t size, size_t rec_size, int nv, int ni);
/* a job of pure computation that the preparations depend on (it makes no picture call): run
 * where they are prepared, in order; the second form's data filled in place, then
 * hal_gfx_job_done() */
void hal_gfx_job_cpu(void (*fn)(const void *data), const void *data, size_t size);
void *hal_gfx_job_cpu_space(void (*fn)(const void *data), size_t size);
/* in a prep: memory for nv vertices / ni indices that the draw is made from (NULL from
 * hal_gfx_prep_index: keep your own, no preparing thread), and whether it is the GPU's: 1
 * yes, 0 the host's, -1 not prepared apart (hal_gfx_draw's own rules) */
hal_vertex *hal_gfx_prep_space(int nv);
uint16_t *hal_gfx_prep_index(int ni);
int hal_gfx_prep_mapped(void);
/* in an issue: a prepared draw (mapped from hal_gfx_prep_mapped) */
void hal_gfx_draw_prepared(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni, int mapped);
/* every picture call made so far carried out and presented (a platform that
 * draws on a thread of its own is a frame late otherwise): before a
 * screenshot */
void hal_gfx_sync(void);
/* the drawing programs a former start made, made now ahead of their first
 * draw (once; src/dx6 calls it at a loading picture, where the game waits) */
void hal_gfx_prewarm(void);
/* 1 when the picture is drawn straight on the display (the Vita's `msaa`):
 * then a Lock of the target is not read back (hal_gfx_read gives black) */
int hal_gfx_direct(void);

/* ---- the auxiliary worker (rules.md « Game HLE off core 0 »: core 2 on the
 * PS Vita, a thread of its own elsewhere): fn(arg) carried out off the game's
 * thread, one job at a time. 0: posted; -1: the worker is still on the last
 * job (or there is none), nothing posted. The caller learns that its job is
 * finished from its own data (fn's last write, with release order); the game's
 * thread never waits for it. */
int hal_aux_post(void (*fn)(void *arg), void *arg);

#endif
