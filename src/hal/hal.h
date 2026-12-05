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
/* a cheap monotonic clock in ns (the draw bench's: study/vita_drawbench; the PS Vita's in
 * microsteps of 1 us) */
uint64_t hal_bench_ns(void);
/* a game text field waits for text (src/hle/exe/textentry.c, each frame it asks): the PS Vita
 * opens its keyboard and types the result as keys; elsewhere nothing (a keyboard is there) */
void hal_text_wanted(void);

/* an option's default in a normal build, and in an enhanced one (SR2_ENHANCED:
 * build_vita.py --enhanced, Linux ENHANCED=1; with the fast builds only): the
 * picture's enhancements on by default there, each still set by its option */
/* the distances' value in an enhanced build, in % of the game's: SR2_ENH_DIST the draw distances
 * (draw_far, view_far), SR2_ENH_DETAIL the detail distances (course_lod, lod_far); 500 both, the
 * PS Vita's 140 and 150 (owner, 2026-12-05: platform/vita/Makefile) */
#ifndef SR2_ENH_DIST
#define SR2_ENH_DIST 500
#endif
#ifndef SR2_ENH_DETAIL
#define SR2_ENH_DETAIL SR2_ENH_DIST
#endif
#ifdef SR2_ENHANCED
#define SR2_ENH(normal, enhanced) (enhanced)
#else
#define SR2_ENH(normal, enhanced) (normal)
#endif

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
#ifndef SR2_FAST_INACCURACY
    float fog;                          /* the fog distance (table fog) or factor (vertex fog) */
#endif
} hal_vertex;
/* The fast builds have no `fog` (2026-11-20, owner: « piste 2 », core 1's cache): their shaders
 * make the fog distance from the position (xform 1 and 2) and every vertex they made carried 0
 * there; 32 bytes a vertex, one cache line, a ninth less to write and for vitaGL to copy. */
#ifdef SR2_FAST_INACCURACY
_Static_assert(sizeof(hal_vertex) == 32, "hal_vertex: one cache line in the fast builds");
#endif

/* a vertex with its normal: the vertices of a draw lit by the GPU (its state's
 * `light`, hal_light below) are these, 48 bytes each, so the GPU reads one
 * interleaved stream (vitaGL needs it so, gfx_gl.c draw_now) and no one copies
 * them to put the normals beside them */
typedef struct {
    hal_vertex v;
    float n[3];
} hal_lit_vertex;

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
    uint8_t flow;                       /* study builds (SCENETAG=1): the scene's flow that made the draw (exe/scene.c's
                                           tag: 1 the course, 2-14 and 16 the sorted items and buckets, else other);
                                           0 in every other build. Read by gfx_gl/occstat.c */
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
    /* a colour fade made by the GPU (fast builds, `fade_gpu`; exe 0x4810b0, src/dx6 d3d/freeze.c): fade 1,
     * the diffuse is mix(diffuse, specular's rgb, fade_t) with alpha 1, the specular's rgb not added (its
     * alpha stays the vertex fog) */
    uint8_t fade;
    float fade_t;
} hal_draw_state;
/* `draw_guard=1` (fast builds, a diagnostic; owner 2026-11-15: screen-wide stretched polygons
 * for a frame on the console): where src/dx6 made the next hal_gfx_draw's vertices, as bits:
 * 1 a frozen mesh's kept conversion, 2 made on the render thread (d3d_draw_gen), 4 a frozen
 * mesh (any mode), 8 lit by deferred lighting, 16 lit by the GPU, 32 a fade made in the copy */
extern uint32_t sr2_draw_src;
/* fast builds: set by src/dx6 while it carries out the course's job (4c, 2026-11-28): the frozen meshes
 * hal_gfx_draw_static gets then are the course's nodes, kept by the platform in one arena of GPU
 * buffers (gl: static.c « the course's arena ») */
extern int sr2_gfx_course;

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
/* the point lights the shader takes (platform/gl/gfx_gl/programs.c: its arrays and its loop's
 * bound, which stops at the lights on); more on a lit loop are lit on the render thread's CPU.
 * 8 until 2026-11-14: the town course had over 8 on in thousands of loops (owner: 16); 32 since
 * 2026-11-20 (owner): Riviera's loops over 16 were lit on core 1's CPU (« light », 1.4-3.4 ms a frame
 * there, run99's profile); the arrays are now sent only up to the lights on, only when they changed
 * (the 2026-11-14 try at 32 sent all 32 at every lit draw: core 1 +0.1-0.2 ms, run4) */
#define HAL_LIGHTS_MAX 32
typedef struct hal_light {
    uint32_t stamp;                     /* changed with any field below but mode (0: unknown): the GL
                                         * backend sends the light's uniforms again only then */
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
     * 2 the vertex's own colours (its diffuse and specular); 3 (2026-12-04, MGameGL's kinds 6-7)
     * kind 1's second colour as the diffuse, alpha 0, and a white specular of alpha q[3]. The point
     * lights then add to them (the second colour too), each one that got some clamped; a second
     * colour that got some has alpha 0 (0x1000c2d0 writes its word whole). */
    uint8_t kind;
    float dir2[4], base2[4], minv2[4];
    /* the texture coordinates made from the position (MGameGL 0x1000cbe0, the cars' bodies; 2026-12-04:
     * were made on the render thread's CPU, 2.2 ms a frame in race 4): tg 1 replaces the vertex's
     * u, v by u = dot(tgu, (x, y, z, 1)), v = dot(tgv, (x, y, z, 1)) on the source's position */
    uint8_t tg;
    float tgu[4], tgv[4];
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
/* Fast builds (D14; performance-facts.md §4s (e)): a draw whose vertices and indices do not change
 * while `ver` does not (a frozen mesh's: id 1.., ver never 0 and never reused for new contents),
 * drawn from a copy the platform keeps in the GPU's memory, so that nothing is copied for it at each
 * frame; 0 when the platform keeps none for it (the caller then draws as usual). Where the draws
 * run (a job, or without a render thread). hal_gfx_static_free(id) gives the copy up (its memory
 * kept until hal_gfx_static_reset, a stage's end: nothing freed while the GPU may read it). */
int hal_gfx_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                        const uint16_t *idx, int ni);
void hal_gfx_static_free(int id);
void hal_gfx_static_reset(void);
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
/* called by a job's fn: 1 when its data stays where it is until the end of the command list being
 * carried out (a render thread's list), 0 when it is gone after fn returns (no render thread) */
int hal_gfx_job_lives(void);
/* fn() called on the render thread at the end of each command list, before the list is written
 * again (one hook; src/dx6 keeps what it still reads from the list) */
void hal_gfx_on_list_end(void (*fn)(void));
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
 * thread, the jobs in the order posted (a ring of 8). 0: posted; -1: the ring
 * is full (or there is no worker), nothing posted. The caller learns that its
 * job is finished from its own data (fn's last write, with release order); the
 * game's thread waits for it only where it reads what the job writes (the
 * weather's update: src/hle/exe/weather.c). */
int hal_aux_post(void (*fn)(void *arg), void *arg);

#endif
