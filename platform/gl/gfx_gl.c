/* gfx_gl.c — src/hal's picture on OpenGL (design D11): the subset common
 * to OpenGL 2.1 and OpenGL ES 2.0, no fixed function. src/dx6 hands over
 * clip-space vertices and the Direct3D state it decided; this file only
 * rasterises: one shader does the legacy texture blend (TEXTUREMAPBLEND),
 * the colour key, the specular sum and the fog, as wined3d does for the
 * oracle. The game draws into a 640x480 framebuffer object; present
 * shows it scaled in the window. In a test run under Xvfb the context is
 * Mesa's llvmpipe (LIBGL_ALWAYS_SOFTWARE=1), as the oracle's. Shared by the
 * platforms; the context is theirs (gl_host.h): SDL3 on Linux, vitaGL on
 * the PS Vita. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gl_host.h"
#include "gfx_gl.h"
#include "hal.h"
#include "prof.h"
#include "work.h"

/* the GL 2.0 / ES 2.0 entry points beyond GL 1.1, and the framebuffer
 * objects (ES 2.0 core, GL 3.0 or ARB_framebuffer_object) */
#define GL_FUNCS(X) \
    X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM2FPROC, glUniform2f) X(PFNGLUNIFORM4FPROC, glUniform4f) \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLBINDBUFFERPROC, glBindBuffer) X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)
#ifdef __vita__                         /* vitaGL exports them: their own types */
#define DECLARE(type, name) static __typeof__(&name) p_##name;
#else
#define DECLARE(type, name) static type p_##name;
#endif
GL_FUNCS(DECLARE)

static int state;                       /* 0 not tried, 1 ready, -1 none */
static GLuint fbo, target, depth, prog, blit_prog;
/* the picture multisampled in a framebuffer object of its own (gl_host_fbo_samples: the Switch, whose
 * Mesa has no multisampled window): drawn in ms_fbo, resolved into fbo's texture before it is shown or
 * read; fb_samples 0 without */
static GLuint ms_fbo, ms_color, ms_depth;
static int fb_samples;
typedef void (*blitfb_fn)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef void (*rbms_fn)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
static blitfb_fn p_blitfb;                                  /* glBlitFramebuffer, glRenderbufferStorageMultisample */
static rbms_fn p_rbms;
#ifndef GL_READ_FRAMEBUFFER                                 /* GL 3.0's, for a header without them (the Vita's) */
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_MAX_SAMPLES
#define GL_MAX_SAMPLES 0x8D57
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
/* the render target's size here: hal_gfx_w/h are the callers' (gfx_thread.c),
 * these follow when the size command is carried out (with the thread, the
 * frame being drawn may still be at the old size) */
static uint32_t tw = 640, th = 480;
/* The size the picture is drawn at: the game's (tw, th), or another the platform asks for
 * (gl_host_render_size: the Switch's screen, 1920x1080 docked for a game of 1280x720, followed when
 * the console is docked or undocked, owner 2026-12-06). The game's pixels (viewports, scissors,
 * clears, the picture read and written back) are scaled to it; its positions are already in GL's
 * own space, so the same picture drawn with more pixels. */
static uint32_t rw = 640, rh = 480;

/* the samples of the multisampled framebuffer object, 0 for none (a weak definition: the Switch's
 * overrides it with its `msaa` option) */
__attribute__((weak)) int gl_host_fbo_samples(void)
{
    return 0;
}

/* the platform's render size for a game of w x h; by default the game's own (a weak definition:
 * a platform that has its own overrides it) */
__attribute__((weak)) void gl_host_render_size(uint32_t w, uint32_t h, uint32_t *out_w, uint32_t *out_h)
{
    *out_w = w, *out_h = h;
}

static int SX(int x)                    /* a game's x (or width) in render pixels */
{
    return rw == tw ? x : (int)((int64_t)x * rw / tw);
}
static int SY(int y)
{
    return rh == th ? y : (int)((int64_t)y * rh / th);
}

/* the colour texture and the depth buffer at the current size */
static void target_storage(void)
{
    glBindTexture(GL_TEXTURE_2D, target);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)rw, (GLsizei)rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glBindRenderbuffer(GL_RENDERBUFFER, depth);
    p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, (GLsizei)rw, (GLsizei)rh);
    if (fb_samples) {
        p_glBindRenderbuffer(GL_RENDERBUFFER, ms_color);
        p_rbms(GL_RENDERBUFFER, fb_samples, GL_RGBA8, (GLsizei)rw, (GLsizei)rh);
        p_glBindRenderbuffer(GL_RENDERBUFFER, ms_depth);
        p_rbms(GL_RENDERBUFFER, fb_samples, GL_DEPTH_COMPONENT24, (GLsizei)rw, (GLsizei)rh);
    }
}

/* the multisampled picture into fbo's texture (shown or read next) */
static void resolve(void)
{
    if (!fb_samples)
        return;
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, ms_fbo);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glDisable(GL_SCISSOR_TEST);
    p_blitfb(0, 0, (GLint)rw, (GLint)rh, 0, 0, (GLint)rw, (GLint)rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
}

/* the platform's render size asked again (gfxgl_target, and after each picture shown): 1 when it
 * changed, the target then made again at it (its picture lost: the next frame draws it) */
static int render_size_update(void)
{
    uint32_t w = tw, h = th;
    gl_host_render_size(tw, th, &w, &h);
    if (!w || !h)
        w = tw, h = th;
    if (w == rw && h == rh)
        return 0;
    rw = w, rh = h;
    fprintf(stderr, "[gfx] the picture drawn at %ux%u (the game's %ux%u)\n", (unsigned)rw, (unsigned)rh, (unsigned)tw,
            (unsigned)th);
    return 1;
}
static GLint u_blit_tex;

#define MAX_TEX GFXGL_MAX_TEX
static GLuint textures[MAX_TEX];        /* hal id -> GL name; id 0 unused */
static uint8_t tex_alpha[MAX_TEX];      /* the texture has non-opaque texels (the format has alpha) */
/* fast builds (the menus' and the scenery's edges):
 * tex_keyonly, every texel opaque or (0,0,0,0): a colour-keyed texture of a
 * format without alpha, as src/dx6 converts it, which is therefore
 * premultiplied (case CKEY 3 below); tex_mip, its mipmaps were made */
static uint8_t tex_keyonly[MAX_TEX], tex_mip[MAX_TEX], tex_uploads[MAX_TEX];

/* The GL state a draw leaves, so that the next draw only sets what differs
 * (vitaGL is the bottleneck at 16:9). The same state at
 * every draw as setting it all, so the same picture. On vitaGL above all:
 * glUseProgram marks every uniform dirty, so a draw that called it reserved
 * and copied both uniform buffers again. Anything else that sets state
 * (clear, read, write, present, texture uploads, the probe's shader) calls
 * forget(), and the next draw sets everything again; a texture's upload,
 * release or the target's storage only change the texture bound. Texture
 * parameters belong to the texture: kept per texture, forgotten when it is
 * uploaded or released. */
enum { U_HAS_TEX, U_TEX_ALPHA, U_BLEND, U_CKEY, U_SPEC, U_FOG, U_FOG_COLOR, U_FOG_RANGE,
       U_XMODE, U_XR0, U_XR1, U_XR2, U_XR3, U_XFOG, U_XTL,
       U_LDIR, U_LQ, U_LBASE, U_LMIN, U_LLO, U_LHI, U_LM0, U_LM1, U_LM2, U_LM3, U_LNFIX, U_LK,
       U_LDIR2, U_LBASE2, U_LMIN2, U_FADE, U_LTGU, U_LTGV, U_N };
enum { L_P, L_D, L_C, L_R, L_F, L_N };                     /* the point lights' uniform arrays */
static struct {
    int valid;
    GLuint tex;
    int vp[4], sc[4];
    float zr[2];
    int blend, bsrc, bdst, ztest, zfunc, zmask, cull, cullface;
} gc;
static const char *const U_NAME[U_N] = { "u_has_tex", "u_tex_alpha", "u_blend", "u_ckey", "u_spec", "u_fog",
                                         "u_fog_color", "u_fog_range", "u_xmode", "u_xr0", "u_xr1", "u_xr2",
                                         "u_xr3", "u_xfog", "u_xtl", "u_ldir", "u_lq", "u_lbase", "u_lmin",
                                         "u_llo", "u_lhi", "u_lm0", "u_lm1", "u_lm2", "u_lm3", "u_lnfix", "u_lk",
                                         "u_ldir2", "u_lbase2", "u_lmin2", "u_fade", "u_ltgu", "u_ltgv" };
static const char *const L_NAME[L_N] = { "u_lp", "u_ld", "u_lc", "u_lr", "u_lf" };
/* a program of the scene and its uniforms: their places (-1: not in it) and
 * the values each was last given (a program keeps its own) */
typedef struct {
    GLuint p;
    GLint tex, loc[U_N], larr[L_N];
    uint8_t ok[U_N], lok[L_N];                  /* lok: how many of each array's lights lv holds as given */
    float v[U_N][4];
    float lv[L_N][HAL_LIGHTS_MAX * 4];          /* the point lights' arrays last given (lok) */
    uint32_t lstamp;                            /* the hal_light stamp whose uniforms it holds (0: none) */
} scene_prog;
static scene_prog mainp;                                    /* the one program with every case */
static const scene_prog *cur_p;                             /* the one in use */
static int32_t tex_param[MAX_TEX][4];                       /* mag, min, wrap, anisotropy: -1 unknown (32 bits:
                                                               GL_CLAMP_TO_EDGE 0x812f is negative in 16, which
                                                               vitaGL and Mesa refused: no texture was ever clamped) */
#ifdef SR2_FAST_INACCURACY
/* off by default on the Vita while its speed is short (owner, 2026-11-09), on
 * (trilinear) in its enhanced build; the PC keeps trilinear (its fast
 * baselines' shots are taken so) */
#ifdef __vita__
#define SR2_MIPMAPS_DEFAULT SR2_ENH(0, 2)
#else
#define SR2_MIPMAPS_DEFAULT 2
#endif
typedef void (*genmip_fn)(GLenum);
static genmip_fn p_genmip;                                  /* glGenerateMipmap, when the context has it */
static unsigned n_mipmapped, n_aniso_on;                    /* for sr2.log: textures given levels, anisotropy set */
static GLenum mip_err, aniso_err;                           /* the first GL error after each, 0 none */
typedef void *(*mapr_fn)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
typedef GLboolean (*unmap_fn)(GLenum);
static mapr_fn p_mapr;                                      /* glMapBufferRange, glUnmapBuffer: the course's arena (static.c) */
static unmap_fn p_unmap;
static int mip_mode(void)
{
    static int m = -1;
    if (m < 0) {
        m = hal_option("mipmaps", SR2_MIPMAPS_DEFAULT);
        m = m < 0 || m > 2 ? 0 : m;
        fprintf(stderr, "[gfx] mipmaps: %s\n", m == 2 ? "trilinear" : m == 1 ? "the nearest level" : "off (options)");
    }
    return m;
}

/* `mip_bias` (hal_option, in tenths, -10 by default; « the
 * mipmaps blur too near »): the level of detail's bias in the drawing
 * programs (texture2D's third argument): -1.0 takes the next sharper level,
 * so the blur starts twice as far. No effect on a texture without mipmaps.
 * The enhanced build: -15 (owner, 2026-11-13: « on the road far away it is a little
 * blurred »): sharper far textures, a little more shimmer on fine patterns. */
static float mip_bias(void)
{
    static int b = 1000;
    if (b == 1000) {
        b = hal_option("mip_bias", SR2_ENH(-10, -15));
        b = b < -40 ? -40 : b > 40 ? 40 : b;
        fprintf(stderr, "[gfx] mipmaps' bias %.1f\n", b / 10.0);
    }
    return (float)b / 10.0f;
}

/* `aniso` (hal_option; 0 by default, 1 in the enhanced builds): the textures'
 * minification anisotropic (gl_host_tex_aniso), sharper on the road and the
 * walls seen at a grazing angle */
static int aniso_on(void)
{
    static int a = -1;
    if (a < 0) {
        a = hal_option("aniso", SR2_ENH(0, 1)) != 0;
        fprintf(stderr, "[gfx] anisotropic filtering %s\n", a ? "on" : "off");
    }
    return a;
}

/* `ckey_fix` (hal_option, 1 by default): a colour-keyed texture's edges
 * without the dark halo (case CKEY 3) */
static int ckey_fix(void)
{
    static int on = -1;
    if (on < 0)
        on = hal_option("ckey_fix", 1) != 0;
    return on;
}
#endif

/* the held opaque draws (SR2_FAST_INACCURACY), drawn before anything else */
#ifdef SR2_FAST_INACCURACY
static void flush_held(void);
static int held_pending(void);                  /* batch.c */
/* the held run drawn from a call that is not a draw: timed apart (prof.h PROF_B_FLUSH),
 * the clock read only when something is held */
static inline void flush_from_call(void)
{
    if (!held_pending())
        return;
    PROF_BEGIN(t_flush);
    flush_held();
    PROF_END(PROF_B_FLUSH, t_flush);
}
#define FLUSH_HELD() flush_from_call()
#else
#define FLUSH_HELD() ((void)0)
#endif

static void forget(void)
{
    gc.valid = 0;
}

static void forget_texture(int id)                         /* id 0: only the binding */
{
    if (id > 0)
        tex_param[id][0] = tex_param[id][1] = tex_param[id][2] = tex_param[id][3] = -1;
    gc.tex = 0;                                             /* the texture bound: unknown */
}

static void set_u(int which, int n, float a, float b, float c, float d)
{
    scene_prog *P = (scene_prog *)cur_p;
    const GLint loc = P->loc[which];
    float v[4] = { a, b, c, d };
    if (loc < 0 || (P->ok[which] && !memcmp(P->v[which], v, sizeof v)))
        return;
    memcpy(P->v[which], v, sizeof v);
    P->ok[which] = 1;
    if (n == 1)
        p_glUniform1f(loc, a);
    else if (n == 2)
        p_glUniform2f(loc, a, b);
    else
        p_glUniform4f(loc, a, b, c, d);
}

enum { A_POS, A_DIFF, A_SPEC, A_UV, A_FOG, A_NRM };
/* the fast builds' vertices carry no fog (hal.h hal_vertex): no a_fog, the fog is 0 where the
 * shader does not make it */
#ifdef SR2_FAST_INACCURACY
#define VS_FOG_ATTR ""
#define VS_FOG_IN "0.0"
#define VS_LAST_ATTR A_UV
#else
#define VS_FOG_ATTR " attribute float a_fog;"
#define VS_FOG_IN "a_fog"
#define VS_LAST_ATTR A_FOG
#endif

static const char *VS =
    "attribute vec4 a_pos; attribute vec4 a_diff; attribute vec4 a_spec; attribute vec2 a_uv;" VS_FOG_ATTR "\n"
    "varying vec4 v_diff; varying vec4 v_spec; varying vec2 v_uv; varying float v_fog;\n"
    "uniform float u_xmode; uniform vec4 u_xr0, u_xr1, u_xr2, u_xr3, u_xfog, u_xtl;\n"
    "void main() {\n"
    "    vec4 p = a_pos; float f = " VS_FOG_IN ";\n"
    "    if (u_xmode > 1.5) {\n"
    "        float w = a_pos.w != 0.0 ? 1.0 / a_pos.w : 1.0;\n"
    "        p = vec4(vec3(a_pos.x * u_xtl.x + u_xtl.y, a_pos.y * u_xtl.z + u_xtl.w, a_pos.z * 2.0 - 1.0) * w, w);\n"
    "        f = w;\n"
    "    } else if (u_xmode > 0.5) {\n"
    "        p = a_pos.x * u_xr0 + a_pos.y * u_xr1 + a_pos.z * u_xr2 + u_xr3;\n"
    "        f = a_pos.x * u_xfog.x + a_pos.y * u_xfog.y + a_pos.z * u_xfog.z + u_xfog.w;\n"
    "    }\n"
    "    gl_Position = p; v_diff = a_diff.bgra; v_spec = a_spec.bgra; v_uv = a_uv; v_fog = f;\n"
    "}\n";

/* u_blend: D3DTBLEND_* as wined3d maps it (ddraw's TEXTUREMAPBLEND): decal and
 * copy select the texture; modulate multiplies colours and takes the
 * texture's alpha when it has one; modulate alpha multiplies both; decal
 * alpha blends the texture over the diffuse by its alpha; add adds */
static const char *FS =
    "uniform sampler2D u_tex; uniform float u_has_tex, u_tex_alpha, u_blend, u_ckey, u_spec, u_fog;\n"
    "uniform vec4 u_fog_color; uniform vec2 u_fog_range;\n"
    "float fog_k(float f) { float r = u_fog_range.y - u_fog_range.x;\n"
    "  return r != 0.0 ? clamp((u_fog_range.y - f) / r, 0.0, 1.0) : (f < u_fog_range.y ? 1.0 : 0.0); }\n"
    "varying vec4 v_diff; varying vec4 v_spec; varying vec2 v_uv; varying float v_fog;\n"
    "void main() {\n"
    "  vec4 c = v_diff;\n"
    "  if (u_has_tex > 0.5) {\n"
    "    vec4 t = texture2D(u_tex, v_uv);\n"
    "    if (u_ckey > 0.5 && t.a < 0.5 && t.r + t.g + t.b < 0.02) discard;\n"
    "    float ta = u_tex_alpha > 0.5 ? t.a : c.a;\n"
    "    if (u_blend < 1.5 || (u_blend > 6.5 && u_blend < 7.5)) c = vec4(t.rgb, ta);\n"
    "    else if (u_blend < 2.5) c = vec4(t.rgb * c.rgb, ta);\n"
    "    else if (u_blend < 3.5) c = vec4(mix(c.rgb, t.rgb, t.a), c.a);\n"
    "    else if (u_blend < 4.5) c = t * c;\n"
    "    else if (u_blend > 7.5) c = vec4(min(t.rgb + c.rgb, 1.0), c.a);\n"
    "    else c = vec4(t.rgb * c.rgb, ta);\n"
    "  }\n"
    "  if (u_spec > 0.5) c.rgb = min(c.rgb + v_spec.rgb, 1.0);\n"
    "  if (u_fog > 0.5) {\n"
    "    float f = u_fog > 1.5 ? v_spec.a : fog_k(v_fog);\n"
    "    c.rgb = mix(u_fog_color.rgb, c.rgb, f);\n"
    "  }\n"
    "  gl_FragColor = c;\n"
    "}\n";

static const char *BLIT_VS =
    "attribute vec4 a_pos; attribute vec2 a_uv; varying vec2 v_uv;\n"
    "void main() { gl_Position = a_pos; v_uv = a_uv; }\n";
static const char *BLIT_FS =
    "uniform sampler2D u_tex; varying vec2 v_uv;\n"
    "void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n";
/* The picture smoothed as it is shown (gl_host_post_aa: the Switch's « Antialiasing » FXAA, owner
 * 2026-12-06: the multisampled framebuffer was too slow): an edge-directed blur after Lottes' FXAA
 * (NVIDIA, 2011; the algorithm, our own code, THIRD_PARTY.md). Where the four diagonal neighbours' luma
 * spread little, the pixel as it is; else the edge's direction from their differences, and the
 * average of samples along it, the wider one kept unless it leaves the neighbourhood's luma range. One
 * pass, nine reads, on the race's frames only (the menus' text stays sharp). */
static const char *FXAA_FS =
    "uniform sampler2D u_tex; uniform vec2 u_px; varying vec2 v_uv;\n"
    "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "vec3 at(vec2 d) { return texture2D(u_tex, v_uv + d).rgb; }\n"
    "void main() {\n"
    "  vec3 m = at(vec2(0.0));\n"
    "  float nw = luma(at(vec2(-1.0, -1.0) * u_px)), ne = luma(at(vec2(1.0, -1.0) * u_px));\n"
    "  float sw = luma(at(vec2(-1.0, 1.0) * u_px)), se = luma(at(vec2(1.0, 1.0) * u_px)), lm = luma(m);\n"
    "  float lo = min(lm, min(min(nw, ne), min(sw, se))), hi = max(lm, max(max(nw, ne), max(sw, se)));\n"
    "  if (hi - lo < max(0.0312, hi * 0.125)) { gl_FragColor = vec4(m, 1.0); return; }\n"
    "  vec2 d = vec2((sw + se) - (nw + ne), (nw + sw) - (ne + se));\n"
    "  float k = 1.0 / (min(abs(d.x), abs(d.y)) + max((nw + ne + sw + se) * 0.03125, 0.0078125));\n"
    "  d = clamp(d * k, -8.0, 8.0) * u_px;\n"
    "  vec3 a = 0.5 * (at(d * -0.1667) + at(d * 0.1667));\n"
    "  vec3 b = 0.5 * a + 0.25 * (at(d * -0.5) + at(d * 0.5));\n"
    "  float lb = luma(b);\n"
    "  gl_FragColor = vec4(lb < lo || lb > hi ? a : b, 1.0);\n"
    "}\n";
static GLuint fxaa_prog;
static GLint u_fxaa_tex, u_fxaa_px;

/* the picture smoothed when shown (FXAA_FS), 0 for not (a weak definition: the Switch's overrides it
 * with its `msaa` option's value 1) */
__attribute__((weak)) int gl_host_post_aa(void)
{
    return 0;
}

static GLuint shader(GLenum kind, const char *body)
{
    const char *src[2] = { gl_host_shader_head(), body };
    GLuint s = p_glCreateShader(kind);
    GLint ok = 0;
    p_glShaderSource(s, 2, src, NULL);
    p_glCompileShader(s);
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "[gfx] shader: %s\n", log);
    }
    return s;
}

static GLuint program(const char *vs, const char *fs)
{
    GLuint p = p_glCreateProgram();
    GLint ok = 0;
    p_glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
    p_glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    p_glBindAttribLocation(p, A_POS, "a_pos");
    p_glBindAttribLocation(p, A_DIFF, "a_diff");
    p_glBindAttribLocation(p, A_SPEC, "a_spec");
    p_glBindAttribLocation(p, A_UV, "a_uv");
    p_glBindAttribLocation(p, A_FOG, "a_fog");
    p_glLinkProgram(p);
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetProgramInfoLog(p, sizeof log, NULL, log);
        fprintf(stderr, "[gfx] program: %s\n", log);
    }
    return p;
}

/* a program's uniform places, its values unknown */
static void uniforms_of(scene_prog *P, GLuint prog)
{
    memset(P, 0, sizeof *P);
    P->p = prog;
    P->tex = p_glGetUniformLocation(prog, "u_tex");
    for (int k = 0; k < U_N; k++)
        P->loc[k] = p_glGetUniformLocation(prog, U_NAME[k]);
    for (int k = 0; k < L_N; k++)
        P->larr[k] = p_glGetUniformLocation(prog, L_NAME[k]);
}

/* the main program's uniforms (looked up again by the probe's "nodiscard" ablation) */
static void main_uniforms(void)
{
    gc.valid = 0;
    uniforms_of(&mainp, prog);
    cur_p = NULL;
}

static int current(void)
{
    if (state == 0) {
        state = -1;
        if (!gl_host_current()) {
            fprintf(stderr, "[gfx] no OpenGL context: nothing drawn\n");
            return 0;
        }
#define LOAD(type, name) if (!(*(void **)&p_##name = gl_host_proc(#name))) { fprintf(stderr, "[gfx] no %s\n", #name); return 0; }
        GL_FUNCS(LOAD)
        fprintf(stderr, "[gfx] %s, %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
#ifdef SR2_FAST_INACCURACY
        *(void **)&p_genmip = gl_host_proc("glGenerateMipmap");     /* optional: no mipmaps without it */
        if (!p_genmip)
            fprintf(stderr, "[gfx] no glGenerateMipmap: no mipmaps\n");
        *(void **)&p_mapr = gl_host_proc("glMapBufferRange"), *(void **)&p_unmap = gl_host_proc("glUnmapBuffer");
#endif
        prog = program(VS, FS);
        blit_prog = program(BLIT_VS, BLIT_FS);
        main_uniforms();
        u_blit_tex = p_glGetUniformLocation(blit_prog, "u_tex");
        if (gl_host_post_aa()) {
            fxaa_prog = program(BLIT_VS, FXAA_FS);
            u_fxaa_tex = p_glGetUniformLocation(fxaa_prog, "u_tex");
            u_fxaa_px = p_glGetUniformLocation(fxaa_prog, "u_px");
            fprintf(stderr, "[gfx] antialiasing: FXAA when the picture is shown (the race's frames)\n");
        }
        fb_samples = gl_host_fbo_samples();
        if (fb_samples) {
            *(void **)&p_blitfb = gl_host_proc("glBlitFramebuffer");
            *(void **)&p_rbms = gl_host_proc("glRenderbufferStorageMultisample");
            GLint most = 0;
            glGetIntegerv(GL_MAX_SAMPLES, &most);
            if (!p_blitfb || !p_rbms || most < 2) {
                fprintf(stderr, "[gfx] msaa %dx: no multisampled framebuffer here (max %d): none\n", fb_samples, (int)most);
                fb_samples = 0;
            } else if (fb_samples > most)
                fb_samples = most;
            if (fb_samples) {
                p_glGenRenderbuffers(1, &ms_color);
                p_glGenRenderbuffers(1, &ms_depth);
            }
        }
        glGenTextures(1, &target);
        p_glGenRenderbuffers(1, &depth);
        target_storage();
        glBindTexture(GL_TEXTURE_2D, target);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        p_glGenFramebuffers(1, &fbo);
        p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
        p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "[gfx] framebuffer incomplete: nothing drawn\n");
            return 0;
        }
        if (fb_samples) {
            p_glGenFramebuffers(1, &ms_fbo);
            p_glBindFramebuffer(GL_FRAMEBUFFER, ms_fbo);
            p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_color);
            p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ms_depth);
            if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                fprintf(stderr, "[gfx] msaa %dx: the multisampled framebuffer incomplete: none\n", fb_samples);
                fb_samples = 0;
                p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            } else {
                fprintf(stderr, "[gfx] msaa %dx: the picture drawn in a multisampled framebuffer, resolved when shown\n",
                        fb_samples);
                glClearColor(0, 0, 0, 1);
                glClearDepth(1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            }
        }
        glClearColor(0, 0, 0, 1);
        glClearDepth(1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        state = 1;
        return 1;
    }
    return state == 1 && gl_host_current();
}

int gfxgl_direct(void)
{
    return gl_host_direct() == 2;               /* multisampled: no read back */
}

int gfxgl_ready(void)
{
    return current() ? 0 : -1;
}

void gfxgl_target(uint32_t w, uint32_t h)
{
    FLUSH_HELD();
    tw = w, th = h;
    render_size_update();
    if (state == 1 && gl_host_current())
        target_storage();
    forget_texture(0);                  /* target_storage binds the target's texture */
}

static void texture_upload(int id, int w, int h, const uint8_t *rgba);

void gfxgl_texture(int id, int w, int h, const uint8_t *rgba)   /* id: 1..GFXGL_MAX_TEX-1, gfx_thread.c's */
{
    FLUSH_HELD();
    if (!current() || id <= 0 || id >= MAX_TEX)
        return;
    PROF_BEGIN(t_texgl);
    texture_upload(id, w, h, rgba);
    PROF_END(PROF_B_TEXGL, t_texgl);
}

/* the texels scanned for alpha, the GL upload and its mipmaps */
static void texture_upload(int id, int w, int h, const uint8_t *rgba)
{
    if (!textures[id])
        glGenTextures(1, &textures[id]);
    int alpha = 0, keyonly = 1;
    for (int i = 0; i < w * h; i++) {
        const uint8_t *px = rgba + 4 * i;
        if (px[3] != 255) {
            alpha = 1;
            if (px[3] || px[0] || px[1] || px[2])
                keyonly = 0;
        }
    }
    tex_alpha[id] = (uint8_t)alpha;
    tex_keyonly[id] = (uint8_t)(alpha && keyonly);
    forget_texture(id);
    glBindTexture(GL_TEXTURE_2D, textures[id]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    tex_mip[id] = 0;
#ifdef SR2_FAST_INACCURACY
    /* `mipmaps` (hal_option; 2 by default: trilinear, 1 the
     * nearest level, 0 none): the smaller levels made by the GPU's library
     * for the textures with power-of-two sides (the game's; not the .bg
     * pictures), used when the game asks for a linear minification. A
     * colour-keyed texture is premultiplied (its keyed texels (0,0,0,0)), so
     * the levels' averages keep its colours (case CKEY 3 divides them back). */
    /* only a texture's first upload: one the game rewrites (its pixels again
     * under the same id) keeps no mipmaps, so the GPU's level making never
     * runs in a race (a suspect of the console's flickering) */
    if (tex_uploads[id] < 255)
        tex_uploads[id]++;
    if (mip_mode() && p_genmip && tex_uploads[id] == 1 && w > 1 && h > 1 && !(w & (w - 1)) && !(h & (h - 1))) {
        p_genmip(GL_TEXTURE_2D);
        tex_mip[id] = 1;
        if (!n_mipmapped++)
            mip_err = glGetError();
    }
#endif
}

void gfxgl_texture_free(int id)
{
    FLUSH_HELD();
    if (id > 0 && id < MAX_TEX && textures[id] && current()) {
        glDeleteTextures(1, &textures[id]);
        textures[id] = 0;
        tex_uploads[id] = 0;
        forget_texture(id);
    }
}

/* Where the game's picture is drawn: the framebuffer object (then shown by
 * the present's blit), or straight on the display (gl_host_direct: the Vita
 * with multisampling), centred, 1:1, when the game's size fits in it; ox, oy
 * its corner there (GL's, from the bottom left). Only a frame that starts by
 * clearing the whole picture and follows one with 3D draws (a race) goes on
 * the display: the display's buffers alternate, so a screen that draws over
 * its former frame (the menus, the records) keeps the framebuffer object. The
 * frame's choice is made at its first call (frame_mode: 0 undecided, 1 the
 * object, 2 the display). */
static int ox, oy, frame_mode, frame_3d, last_3d;
static void frame_decide(int full_clear)
{
    if (frame_mode)
        return;
    frame_mode = gl_host_direct() && full_clear && last_3d ? 2 : 1;
}

static GLuint draw_fb(void)
{
    int ww = (int)rw, wh = (int)rh;
    if (!frame_mode)
        frame_decide(0);
    if (frame_mode == 2) {
        gl_host_size(&ww, &wh);
        if ((int)rw <= ww && (int)rh <= wh) {
            ox = (ww - (int)rw) / 2, oy = (wh - (int)rh) / 2;
            return 0;
        }
    }
    ox = oy = 0;
    return fb_samples ? ms_fbo : fbo;
}

static void bind_target(void)
{
    p_glBindFramebuffer(GL_FRAMEBUFFER, draw_fb());
    glViewport(ox, oy, rw, rh);
}

void gfxgl_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z)
{
    FLUSH_HELD();
    if (!current())
        return;
    forget();
    frame_decide((flags & 1) && x1 <= 0 && y1 <= 0 && x2 >= (int)tw && y2 >= (int)th);
    bind_target();
    glEnable(GL_SCISSOR_TEST);
    glScissor(SX(x1) + ox, (int)rh - SY(y2) + oy, SX(x2) - SX(x1), SY(y2) - SY(y1));
    glClearColor((float)(argb >> 16 & 255) / 255.0f, (float)(argb >> 8 & 255) / 255.0f, (float)(argb & 255) / 255.0f,
                 (float)(argb >> 24) / 255.0f);
    glClearDepth(z);
    glDepthMask(GL_TRUE);
    glClear((flags & 1 ? GL_COLOR_BUFFER_BIT : 0) | (flags & 2 ? GL_DEPTH_BUFFER_BIT : 0));
}

#ifdef SR2_PROF
/* the ablation "nodiscard": the same shader with the colour key's discard
 * replaced by a write of the texel's alpha (the uniform stays used), rebuilt
 * when the ablation changes. A fragment shader that can discard may cost the
 * GPU its early depth rejection; this tells whether the game pays for it. */
static void prof_variant(void)
{
    static int nodiscard;
    static char fs[4096];
    int want = PROF_ABL(PROF_ABL_NODISCARD);
    if (want == nodiscard)
        return;
    nodiscard = want;
    const char *cut = strstr(FS, "discard;");
    if (want && cut && strlen(FS) + 8 < sizeof fs) {
        snprintf(fs, sizeof fs, "%.*st.a = 0.0;%s", (int)(cut - FS), FS, cut + 8);
        prog = program(VS, fs);
    } else
        prog = program(VS, FS);
    main_uniforms();
    fprintf(stderr, "[gfx] probe: main shader %s its discard\n", want ? "without" : "with");
}
#endif

static GLenum blend_factor(int d3d)
{
    static const GLenum F[] = { GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA,
                                GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR,
                                GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE };
    return d3d >= 1 && d3d <= 11 ? F[d3d] : GL_ONE;
}

static const GLenum CMP[] = { GL_ALWAYS, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS };

#ifdef SR2_FAST_INACCURACY
static hal_vertex *held_space(int nv);          /* batch.c */
static const hal_vertex *own_space;             /* the space last given out, in held_v */
#endif

/* The memory a job writes its draw's vertices into (d3d.c), or NULL: the job
 * then keeps them in its own. The fast builds give out the end of batch.c's
 * held_v, so a held draw's vertices are not copied again (held_space). Until
 * 2026-11-12 the Vita could also hand out vitaGL's scratch memory (`scratch=1`:
 * drawn through a buffer object, no copy by vitaGL); given up: on the console
 * the GPU read garbled vertices from it, then locked up (study/log/2026-11-12.md). */
hal_vertex *gfxgl_vertex_space(int nv)
{
#ifdef SR2_FAST_INACCURACY
    own_space = nv > 0 && current() ? held_space(nv) : NULL;
    return (hal_vertex *)own_space;
#else
    (void)nv;
    return NULL;
#endif
}

#include "gfx_gl/programs.c"
/* the draw calls (the bench's split wraps them: gfx_gl.h SR2_DS_*) */
#define GL_DRAW_ELEMS(ptr) glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, (ptr))
#define GL_DRAW_ARRAYS() glDrawArrays(MODE[prim], 0, nv)
#ifdef SR2_C1SPLIT
/* the bench's split (gfx_gl.h): the draw call alone, from client arrays or from GPU buffers, with its
 * vertices (a client draw's are copied by vitaGL inside the call) */
#define DS_CALL_PART() (draw_vb ? SR2_DS_CALL_VB : SR2_DS_CALL_CL)
#define GL_DRAW_ELEMS_T(ptr)                                                                    \
    do {                                                                                        \
        const int ds_p_ = DS_CALL_PART();                                                       \
        sr2_gfx_ds_v[ds_p_] += (uint64_t)nv;                                                    \
        SR2_DS_WRAP(ds_p_, GL_DRAW_ELEMS(ptr));                                                 \
    } while (0)
#define GL_DRAW_ARRAYS_T()                                                                      \
    do {                                                                                        \
        const int ds_p_ = DS_CALL_PART();                                                       \
        sr2_gfx_ds_v[ds_p_] += (uint64_t)nv;                                                    \
        SR2_DS_WRAP(ds_p_, GL_DRAW_ARRAYS());                                                   \
    } while (0)
#else
#define GL_DRAW_ELEMS_T(ptr) GL_DRAW_ELEMS(ptr)
#define GL_DRAW_ARRAYS_T() GL_DRAW_ARRAYS()
#endif

#ifdef SR2_FAST_INACCURACY
static GLuint draw_vb, draw_ib;                 /* draw_now's source when set: a static draw's GPU buffers (static.c) */
#else
#define draw_vb 0u
#define draw_ib 0u
#endif


static void draw_now_body(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
static void draw_now(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    SR2_DS_WRAP(SR2_DS_STATE, draw_now_body(s, prim, v, nv, idx, ni));   /* the bench's split (gfx_gl.h) */
}

static void draw_now_body(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    static const GLenum MODE[] = { GL_TRIANGLES, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
    if (!current() || prim < 1 || prim > 6 || PROF_ABL(PROF_ABL_NODRAW))
        return;
#ifdef SR2_PROF
    prof_variant();
#endif
    int full = !gc.valid;
    if (full) {                         /* after anything else: the draw's whole state */
        p_glBindFramebuffer(GL_FRAMEBUFFER, draw_fb());
        glEnable(GL_SCISSOR_TEST);
        for (int a = A_POS; a <= VS_LAST_ATTR; a++)
            p_glEnableVertexAttribArray((GLuint)a);
        gc.tex = 0;
        gc.valid = 1;
    }
    if (full)
        (void)draw_fb();                        /* ox, oy for this frame's target */
    if (s->xform == 1)
        frame_3d = 1;
    if (full || gc.vp[0] != ox || gc.vp[1] != oy || gc.vp[2] != (int)rw || gc.vp[3] != (int)rh) {
        glViewport(ox, oy, rw, rh);
        gc.vp[0] = ox, gc.vp[1] = oy, gc.vp[2] = (int)rw, gc.vp[3] = (int)rh;
    }
    int sc[4] = { SX(s->vp_x) + ox, (int)rh - SY(s->vp_y + s->vp_h) + oy, SX(s->vp_x + s->vp_w) - SX(s->vp_x),
                  SY(s->vp_y + s->vp_h) - SY(s->vp_y) };
    {
        /* the game's viewport can reach past the picture (the wide patch's 4:3 menus: above its
         * top); the scissor cut to the picture first, the same pixels in GL, because vitaGL
         * converts a region past its framebuffer's edge two ways (its stencil mask and its tile
         * clip) that then disagree: a band cut off the top of SELECT YEAR / GAME / CAR at
         * 720x540 on the console (owner, 2026-11-15) */
        const int x0 = sc[0] > ox ? sc[0] : ox, y0 = sc[1] > oy ? sc[1] : oy;
        const int x1 = sc[0] + sc[2] < ox + (int)rw ? sc[0] + sc[2] : ox + (int)rw;
        const int y1 = sc[1] + sc[3] < oy + (int)rh ? sc[1] + sc[3] : oy + (int)rh;
        if (x0 != sc[0] || y0 != sc[1] || x1 != sc[0] + sc[2] || y1 != sc[1] + sc[3]) {
            static unsigned said;
            if (said < 8 && said++ < 8)
                fprintf(stderr, "[gfx] a viewport past the picture (%d %d %d %d, picture %ux%u): the scissor cut to it\n",
                        s->vp_x, s->vp_y, s->vp_w, s->vp_h, tw, th);
            sc[0] = x0, sc[1] = y0, sc[2] = x1 > x0 ? x1 - x0 : 0, sc[3] = y1 > y0 ? y1 - y0 : 0;
        }
    }
    if (PROF_ABL(PROF_ABL_TINY))
        sc[0] = sc[1] = 0, sc[2] = sc[3] = 1;
    if (full || memcmp(sc, gc.sc, sizeof sc)) {
        glScissor(sc[0], sc[1], sc[2], sc[3]);
        memcpy(gc.sc, sc, sizeof sc);
    }
    if (full || gc.zr[0] != s->z_min || gc.zr[1] != s->z_max) {
        glDepthRange(s->z_min, s->z_max);
        gc.zr[0] = s->z_min, gc.zr[1] = s->z_max;
    }
    /* SR2_GFX_FAULT=notex: every draw untextured, a fault on purpose that the
     * shot comparison must catch (docs/testing: the deliberate fault) */
    static int notex = -1;
    if (notex < 0) {
        const char *f = getenv("SR2_GFX_FAULT");
        notex = f && !strcmp(f, "notex");
    }
    int t = !notex && s->texture > 0 && s->texture < MAX_TEX && textures[s->texture] && !PROF_ABL(PROF_ABL_NOTEX) ? s->texture : 0;
    const scene_prog *P = program_for(s, t);
    if (full || cur_p != P) {
        p_glUseProgram(P->p);
        p_glUniform1i(P->tex, 0);
        cur_p = P;
    }
    set_u(U_HAS_TEX, 1, t ? 1.0f : 0.0f, 0, 0, 0);
    if (t) {
        if (gc.tex != textures[t]) {
            glBindTexture(GL_TEXTURE_2D, textures[t]);
            gc.tex = textures[t];
        }
        int32_t mag = s->tex_linear_mag && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST;
        int32_t min = s->tex_linear_min && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST;
#ifdef SR2_FAST_INACCURACY
        /* mipmaps (and anisotropy, below) for the 3D only: a pretransformed (2D) draw keeps its
         * texture's full level (owner, 2026-11-13: lines around the HUD's gauges and on the SEGA
         * logo in the enhanced build, the smaller levels blending a sprite's edges with what
         * lies beside it in its texture) */
        const int flat2d = s->xform == 2;
        if (tex_mip[t] && min == GL_LINEAR && !flat2d)
            min = mip_mode() == 2 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST;
#endif
        int32_t wrap = s->tex_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        int32_t *tp = tex_param[t];
        if (tp[0] != mag)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag), tp[0] = mag;
        const int min_set = tp[1] != min;
        if (min_set)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min), tp[1] = min;
#ifdef SR2_FAST_INACCURACY
        /* anisotropy only on a mipmapped texture drawn in 3D, and taken off again: it stays on a
         * texture once set, and a texture without mipmaps (the native .bg picture) or a 2D draw took
         * it from a 3D one before (owner, 2026-11-13: lines on the SEGA logo and the title; on Linux
         * the title's picture equals the normal build's with aniso=0) */
        const int32_t an = min != GL_NEAREST && tex_mip[t] && !flat2d && aniso_on();
        if (min_set || tp[3] != an) {
            gl_host_tex_aniso(an), tp[3] = an;
            if (an && !n_aniso_on++)
                aniso_err = glGetError();
        }
#endif
        if (tp[2] != wrap) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
            tp[2] = wrap;
        }
        set_u(U_TEX_ALPHA, 1, tex_alpha[t] ? 1.0f : 0.0f, 0, 0, 0);
    }
    set_u(U_BLEND, 1, (float)s->tex_blend, 0, 0, 0);
    set_u(U_CKEY, 1, s->colorkey ? 1.0f : 0.0f, 0, 0, 0);
    set_u(U_SPEC, 1, s->specular ? 1.0f : 0.0f, 0, 0, 0);
    set_u(U_FOG, 1, PROF_ABL(PROF_ABL_NOFOG) ? 0.0f : (float)s->fog, 0, 0, 0);
    set_u(U_FOG_COLOR, 4, (float)(s->fog_color >> 16 & 255) / 255.0f, (float)(s->fog_color >> 8 & 255) / 255.0f,
          (float)(s->fog_color & 255) / 255.0f, 1.0f);
    set_u(U_FOG_RANGE, 2, s->fog_start, s->fog_end, 0, 0);
    set_u(U_XMODE, 1, (float)s->xform, 0, 0, 0);
    if (s->fade)
        set_u(U_FADE, 1, s->fade_t, 0, 0, 0);
    if (s->xform == 1) {
        for (int r = 0; r < 4; r++)
            set_u(U_XR0 + r, 4, s->xr[r][0], s->xr[r][1], s->xr[r][2], s->xr[r][3]);
        set_u(U_XFOG, 4, s->xfog[0], s->xfog[1], s->xfog[2], s->xfog[3]);
    } else if (s->xform == 2)
        set_u(U_XTL, 4, s->xtl[0], s->xtl[1], s->xtl[2], s->xtl[3]);
    /* MGameGL's lighting by the GPU (hal.h hal_light): only a program of its
     * own case has it; the normals follow the vertices (a sixth attribute) */
    const hal_light *L = s->light && s->xform == 1 ? s->light : NULL;
    if (s->fade && P == &mainp) {
        static int said;
        if (!said++)
            fprintf(stderr, "[gfx] a draw faded by the GPU without its program (shader_variants=0, or it did not build): colours "
                            "wrong\n");
    }
    if (L && P == &mainp) {
        static int said;
        if (!said++)
            fprintf(stderr, "[gfx] a lit draw without its program (shader_variants=0, or it did not build): colours wrong\n");
        L = NULL;
    }
    if (L && L->stamp && P->lstamp == L->stamp) {
        p_glEnableVertexAttribArray(A_NRM);     /* the same light as this program's last: its uniforms hold */
    } else if (L) {
        ((scene_prog *)P)->lstamp = L->stamp;
        set_u(U_LDIR, 4, L->dir[0], L->dir[1], L->dir[2], L->tg ? 1.0f : 0.0f);   /* w: the texture coordinates made */
        if (L->tg) {
            set_u(U_LTGU, 4, L->tgu[0], L->tgu[1], L->tgu[2], L->tgu[3]);
            set_u(U_LTGV, 4, L->tgv[0], L->tgv[1], L->tgv[2], L->tgv[3]);
        }
        set_u(U_LQ, 4, L->q[0], L->q[1], L->q[2], L->q[3]);
        set_u(U_LBASE, 4, L->base[0], L->base[1], L->base[2], L->base[3]);
        set_u(U_LMIN, 4, L->minv[0], L->minv[1], L->minv[2], L->minv[3]);
        set_u(U_LLO, 4, L->lo[0], L->lo[1], L->lo[2], L->lo[3]);
        set_u(U_LHI, 4, L->hi[0], L->hi[1], L->hi[2], L->hi[3]);
        for (int r = 0; r < 4; r++)
            set_u(U_LM0 + r, 4, L->m[r][0], L->m[r][1], L->m[r][2], L->m[r][3]);
        set_u(U_LNFIX, 4, L->nfix[0], L->nfix[1], L->nfix[2], L->nfix[3]);
        set_u(U_LK, 4, L->zero, L->k1, L->rot_normal ? 1.0f : 0.0f, (float)L->n);
        set_u(U_LDIR2, 4, L->dir2[0], L->dir2[1], L->dir2[2], L->dir2[3]);
        set_u(U_LBASE2, 4, L->base2[0], L->base2[1], L->base2[2], L->base2[3]);
        set_u(U_LMIN2, 4, L->minv2[0], L->minv2[1], L->minv2[2], (float)L->kind);
        if (L->n) {                             /* each array's lights on (the shader's loop stops at L->n), sent only
                                                   when they changed, as set_u (2026-11-20: was all HAL_LIGHTS_MAX) */
            const float *arr[L_N] = { &L->lp[0][0], &L->ld[0][0], &L->lc[0][0], &L->lr[0][0], &L->lf[0][0] };
            scene_prog *Pw = (scene_prog *)P;
            const int n = L->n > HAL_LIGHTS_MAX ? HAL_LIGHTS_MAX : L->n;
            const size_t nb = (size_t)n * 4 * sizeof(float);
            for (int k = 0; k < L_N; k++)
                if (P->larr[k] >= 0 && (P->lok[k] < n || memcmp(P->lv[k], arr[k], nb))) {
                    p_glUniform4fv(P->larr[k], n, arr[k]);
                    memcpy(Pw->lv[k], arr[k], nb);
                    if (Pw->lok[k] < n)
                        Pw->lok[k] = (uint8_t)n;    /* the GPU's slots past n keep what lv holds there */
                }
        }
        p_glEnableVertexAttribArray(A_NRM);
    }
    int blend = s->blend && !PROF_ABL(PROF_ABL_NOBLEND);
    if (full || gc.blend != blend) {
        if (blend)
            glEnable(GL_BLEND);
        else
            glDisable(GL_BLEND);
        gc.blend = blend;
        gc.bsrc = gc.bdst = -1;
    }
    if (blend && (gc.bsrc != s->src_blend || gc.bdst != s->dst_blend)) {
        glBlendFunc(blend_factor(s->src_blend), blend_factor(s->dst_blend));
        gc.bsrc = s->src_blend, gc.bdst = s->dst_blend;
    }
    int ztest = s->z_test != 0;
    if (full || gc.ztest != ztest) {
        if (ztest)
            glEnable(GL_DEPTH_TEST);
        else
            glDisable(GL_DEPTH_TEST);
        gc.ztest = ztest;
        gc.zfunc = -1;
    }
    int zfunc = s->z_func <= 8 ? s->z_func : 0;
    if (ztest && gc.zfunc != zfunc) {
        glDepthFunc(CMP[zfunc]);
        gc.zfunc = zfunc;
    }
    int zmask = s->z_write != 0;
    if (full || gc.zmask != zmask) {
        glDepthMask(zmask ? GL_TRUE : GL_FALSE);
        gc.zmask = zmask;
    }
    /* clockwise as seen on the screen: the picture is shown the right way
     * up, so Direct3D's counter-clockwise is ours (y down there, y up here
     * flips both the coordinates and the viewer) */
    int cull = s->cull != 0;
    if (full || gc.cull != cull) {
        if (cull) {
            glEnable(GL_CULL_FACE);
            glFrontFace(GL_CCW);
        } else
            glDisable(GL_CULL_FACE);
        gc.cull = cull;
        gc.cullface = -1;
    }
    if (cull && gc.cullface != s->cull) {
        glCullFace(s->cull == 2 ? GL_FRONT : GL_BACK);
        gc.cullface = s->cull;
    }
    /* A draw lit by the GPU (s->light) comes as hal_lit_vertex, its normal after each vertex
     * (48 bytes), written so by d3d.c: one interleaved stream. vitaGL takes client arrays
     * whose first two attributes lie within one stride as one packed stream (custom_shaders.c
     * is_packed) and reads every attribute at its distance from the first, cut to 16 bits:
     * normals in an array of their own were read from the wrong place (wrong colours on the
     * cars and the crowd). Its stride holds even when L was dropped above. */
    const GLsizei vs = s->light ? (GLsizei)sizeof(hal_lit_vertex) : (GLsizei)sizeof *v;
#ifdef SR2_FAST_INACCURACY
    if (draw_vb) {                              /* a static draw: from its GPU buffers, nothing copied (static.c) */
#define OFF(f) ((const void *)offsetof(hal_vertex, f))
        p_glBindBuffer(GL_ARRAY_BUFFER, draw_vb);
        p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, vs, OFF(x));
        p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, OFF(diffuse));
        p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, OFF(specular));
        p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, vs, OFF(u));
#undef OFF
        if (L)
            p_glVertexAttribPointer(A_NRM, 3, GL_FLOAT, GL_FALSE, vs, (const void *)offsetof(hal_lit_vertex, n));
        p_glBindBuffer(GL_ARRAY_BUFFER, 0);     /* every draw sets its attributes again before it draws */
        if (draw_ib) {
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, draw_ib);
            GL_DRAW_ELEMS_T(NULL);
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        } else if (idx)                         /* the course's arena: its vertices in the buffer, the indices ours */
            GL_DRAW_ELEMS_T(idx);
        else
            GL_DRAW_ARRAYS_T();
        if (L)
            p_glDisableVertexAttribArray(A_NRM);
        return;
    }
#endif
    const hal_lit_vertex *lv = (const hal_lit_vertex *)(const void *)v;
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, vs, &v->x);
    p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, &v->diffuse);
    p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, &v->specular);
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, vs, &v->u);
#ifndef SR2_FAST_INACCURACY
    p_glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, vs, &v->fog);
#endif
    if (L)
        p_glVertexAttribPointer(A_NRM, 3, GL_FLOAT, GL_FALSE, vs, lv->n);
    WORK_R_ADD(WR_CL_DRAWS, 1);                 /* bench.csv's r_cl_* (work.h): what vitaGL copies */
    WORK_R_ADD(WR_CL_VBYTES, (size_t)nv * (size_t)vs);
    WORK_R_ADD(WR_CL_IBYTES, idx ? (size_t)ni * 2 : 0);
    if (L)
        WORK_R_ADD(WR_CL_LIT_VBYTES, (size_t)nv * (size_t)vs);
    if (s->xform == 2)
        WORK_R_ADD(WR_CL_2D_VBYTES, (size_t)nv * (size_t)vs);
    if (idx)
        GL_DRAW_ELEMS_T(idx);
    else
        GL_DRAW_ARRAYS_T();
    if (L)
        p_glDisableVertexAttribArray(A_NRM);
}

#ifdef SR2_FAST_INACCURACY
/* hal.h sr2_draw_src: where the draw now comes from (the bench's counters, work.h WR_CL_IN_*) */
uint32_t sr2_draw_src;
int sr2_gfx_course;                             /* hal.h: the draws now are the course's (static.c's arena) */
#endif

#include "gfx_gl/batch.c"
#include "gfx_gl/static.c"


void gfxgl_read(uint8_t *rgba)
{
    FLUSH_HELD();
    if (!current()) {
        memset(rgba, 0, (size_t)tw * th * 4);
        return;
    }
    forget();
    GLuint fb = draw_fb();
    if (fb && fb == ms_fbo)                     /* multisampled: read from its resolved picture */
        resolve(), fb = fbo;
    if (fb == 0 && gl_host_direct() == 2) {     /* (not in a menu: those frames keep the object) */     /* on the display, multisampled: not read back */
        static int said;
        if (!said++)
            fprintf(stderr, "[gfx] the picture is drawn on the display: a read back gives black\n");
        memset(rgba, 0, (size_t)tw * th * 4);
        return;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    if (rw != tw || rh != th) {                 /* drawn at another size: read there, each game pixel its nearest */
        static uint8_t *big;
        static size_t big_size;
        const size_t nb = (size_t)rw * rh * 4;
        if (big_size < nb) {
            free(big);
            big = malloc(nb);
            big_size = big ? nb : 0;
        }
        if (!big) {
            memset(rgba, 0, (size_t)tw * th * 4);
            return;
        }
        glReadPixels(ox, oy, (GLsizei)rw, (GLsizei)rh, GL_RGBA, GL_UNSIGNED_BYTE, big);
        for (uint32_t y = 0; y < th; y++) {     /* the rows turned over as below: the caller's go down */
            const uint32_t sy = (uint32_t)(((uint64_t)(th - 1 - y) * 2 + 1) * rh / (2 * th));
            const uint32_t *src = (const uint32_t *)(big + (size_t)sy * rw * 4);
            uint32_t *dst = (uint32_t *)(rgba + (size_t)y * tw * 4);
            for (uint32_t x = 0; x < tw; x++)
                dst[x] = src[(uint32_t)(((uint64_t)x * 2 + 1) * rw / (2 * tw))];
        }
        return;
    }
    glReadPixels(ox, oy, (GLsizei)tw, (GLsizei)th, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    /* GL's rows go up from the bottom: the caller's go down */
    static uint8_t *row;
    static size_t row_size;
    size_t n = (size_t)tw * 4;
    if (row_size < n) {
        free(row);
        row = malloc(n);
        row_size = row ? n : 0;
    }
    for (uint32_t y = 0; row && y < th / 2; y++) {
        uint8_t *a = rgba + (size_t)y * n, *b = rgba + (size_t)(th - 1 - y) * n;
        memcpy(row, a, n);
        memcpy(a, b, n);
        memcpy(b, row, n);
    }
}

void gfxgl_write(const uint8_t *rgba)
{
    FLUSH_HELD();
    static GLuint tex;
    static const float QUAD[] = { -1, 1, 0, 1, 0, 0,  1, 1, 0, 1, 1, 0,  -1, -1, 0, 1, 0, 1,  1, -1, 0, 1, 1, 1 };
    if (!current())
        return;
    forget();
    if (!tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    if (rgba) {                         /* NULL: the texture holds them already */
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    }
    bind_target();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glDepthRange(0, 1);
    p_glUseProgram(blit_prog);
    p_glUniform1i(u_blit_tex, 0);
    p_glDisableVertexAttribArray(A_DIFF);
    p_glDisableVertexAttribArray(A_SPEC);
    p_glDisableVertexAttribArray(A_FOG);
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), QUAD);
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), QUAD + 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void gfxgl_present(void)
{
    static_frame();                             /* the frozen meshes' buffers: their frame count (static.c) */
    FLUSH_HELD();
    static const float QUAD[] = { -1, -1, 0, 1, 0, 0,  1, -1, 0, 1, 1, 0,  -1, 1, 0, 1, 0, 1,  1, 1, 0, 1, 1, 1 };
    if (!current())
        return;
    forget();
#ifdef SR2_PROF
    static int sync = -1;
    if (sync < 0)
        sync = sr2_prof_cfg_int("sync", 0);
    if (sync) {                         /* the GPU's backlog of the game's pass, as a wait of its own */
        PROF_BEGIN(t_fin);
        glFinish();
        PROF_END(PROF_B_FINISH, t_fin);
    }
#endif
    const int on_display = draw_fb() == 0;
    last_3d = frame_3d, frame_3d = 0, frame_mode = 0;   /* the next frame decides again */
    if (on_display) {                           /* drawn on the display: shown as it is */
        PROF_BEGIN(t_swap0);
        SR2_DS_WRAP(SR2_DS_SWAP, gl_host_swap());
        PROF_END(PROF_B_SWAP, t_swap0);
        int ww = (int)tw, wh = (int)th;         /* the next frame's bars black (the game clears its own part) */
        gl_host_size(&ww, &wh);
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, ww, wh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        forget();
        if (render_size_update())
            target_storage(), forget_texture(0);
        return;
    }
    PROF_BEGIN(t_blit);
    resolve();
    int ww = (int)tw, wh = (int)th;
    gl_host_size(&ww, &wh);
    /* the picture, at its own aspect, as large as the window allows, centred */
    int w = ww, h = (int)((int64_t)ww * th / tw);
    if (h > wh) {
        h = wh;
        w = (int)((int64_t)wh * tw / th);
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthRange(0, 1);
    glViewport(0, 0, ww, wh);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport((ww - w) / 2, (wh - h) / 2, w, h);
    glBindTexture(GL_TEXTURE_2D, target);
    if (fxaa_prog && last_3d) {                 /* a race's frame: smoothed (gl_host_post_aa) */
        p_glUseProgram(fxaa_prog);
        p_glUniform1i(u_fxaa_tex, 0);
        p_glUniform2f(u_fxaa_px, 1.0f / (float)rw, 1.0f / (float)rh);
    } else {
        p_glUseProgram(blit_prog);
        p_glUniform1i(u_blit_tex, 0);
    }
    p_glDisableVertexAttribArray(A_DIFF);   /* the last draw's arrays are gone */
    p_glDisableVertexAttribArray(A_SPEC);
    p_glDisableVertexAttribArray(A_FOG);
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), QUAD);
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), QUAD + 4);
    if (!PROF_ABL(PROF_ABL_NOBLIT))
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    PROF_END(PROF_B_BLIT, t_blit);
    PROF_BEGIN(t_swap);
    SR2_DS_WRAP(SR2_DS_SWAP, gl_host_swap());
    PROF_END(PROF_B_SWAP, t_swap);
    if (render_size_update())                   /* the platform's size changed (the Switch docked): from the next frame */
        target_storage(), forget_texture(0);
#ifdef SR2_FAST_INACCURACY
    static unsigned shown;                      /* the filters at work, said twice (owner: « tu es sûr ? ») */
    if (++shown == 1800 || shown == 18000) {
        fprintf(stderr, "[gfx] after %u pictures: %u textures given mipmaps (GL error 0x%x), anisotropy set %u times "
                "(GL error 0x%x)\n", shown, n_mipmapped, (unsigned)mip_err, n_aniso_on, (unsigned)aniso_err);
    }
#endif
}
