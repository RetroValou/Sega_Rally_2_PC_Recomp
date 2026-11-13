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
/* the render target's size here: hal_gfx_w/h are the callers' (gfx_thread.c),
 * these follow when the size command is carried out (with the thread, the
 * frame being drawn may still be at the old size) */
static uint32_t tw = 640, th = 480;

/* the colour texture and the depth buffer at the current size */
static void target_storage(void)
{
    glBindTexture(GL_TEXTURE_2D, target);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)tw, (GLsizei)th, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glBindRenderbuffer(GL_RENDERBUFFER, depth);
    p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, (GLsizei)tw, (GLsizei)th);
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
       U_LDIR2, U_LBASE2, U_LMIN2, U_N };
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
                                         "u_ldir2", "u_lbase2", "u_lmin2" };
static const char *const L_NAME[L_N] = { "u_lp", "u_ld", "u_lc", "u_lr", "u_lf" };
/* a program of the scene and its uniforms: their places (-1: not in it) and
 * the values each was last given (a program keeps its own) */
typedef struct {
    GLuint p;
    GLint tex, loc[U_N], larr[L_N];
    uint8_t ok[U_N], lok[L_N];
    float v[U_N][4];
    float lv[L_N][HAL_LIGHTS_MAX * 4];          /* the point lights' arrays last given (lok) */
} scene_prog;
static scene_prog mainp;                                    /* the one program with every case */
static const scene_prog *cur_p;                             /* the one in use */
static int16_t tex_param[MAX_TEX][3];                       /* mag, min, wrap: -1 unknown */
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
        tex_param[id][0] = tex_param[id][1] = tex_param[id][2] = -1;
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

static const char *VS =
    "attribute vec4 a_pos; attribute vec4 a_diff; attribute vec4 a_spec; attribute vec2 a_uv; attribute float a_fog;\n"
    "varying vec4 v_diff; varying vec4 v_spec; varying vec2 v_uv; varying float v_fog;\n"
    "uniform float u_xmode; uniform vec4 u_xr0, u_xr1, u_xr2, u_xr3, u_xfog, u_xtl;\n"
    "void main() {\n"
    "    vec4 p = a_pos; float f = a_fog;\n"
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
    "    float f = u_fog > 1.5 ? v_spec.a : clamp((u_fog_range.y - v_fog) / (u_fog_range.y - u_fog_range.x), 0.0, 1.0);\n"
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
#endif
        prog = program(VS, FS);
        blit_prog = program(BLIT_VS, BLIT_FS);
        main_uniforms();
        u_blit_tex = p_glGetUniformLocation(blit_prog, "u_tex");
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
    int ww = (int)tw, wh = (int)th;
    if (!frame_mode)
        frame_decide(0);
    if (frame_mode == 2) {
        gl_host_size(&ww, &wh);
        if ((int)tw <= ww && (int)th <= wh) {
            ox = (ww - (int)tw) / 2, oy = (wh - (int)th) / 2;
            return 0;
        }
    }
    ox = oy = 0;
    return fbo;
}

static void bind_target(void)
{
    p_glBindFramebuffer(GL_FRAMEBUFFER, draw_fb());
    glViewport(ox, oy, tw, th);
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
    glScissor(x1 + ox, (int)th - y2 + oy, x2 - x1, y2 - y1);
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

#ifdef SR2_FAST_INACCURACY
/* Plan 2b (owner, 2026-11-12): a frozen mesh's vertices, once converted (d3d.c, plan 2a), and
 * its indices kept in GPU buffers of their own, uploaded once a version (hal_gfx_draw_static):
 * its draws then copy nothing, neither here nor in vitaGL (run26: moving vertex data is what
 * costs core 1). Held and sorted as the others, never merged. `static_vbo=0` turns it off. */
#define GFX_STATIC_MAX 8192
static struct { GLuint vb, ib; uint32_t ver; } stat_buf[GFX_STATIC_MAX];
static GLuint draw_vb, draw_ib;                 /* draw_now's source when set: a static draw's buffers */
/* buffers given up while held draws may still read them: deleted after the next flush (a
 * flush to delete them at once regrouped the sort: 430 pixels of arcade's s11000 moved) */
static GLuint stat_dead[1024];
static int stat_ndead;
static void static_reap(void)                   /* batch.c flush_held, at its end */
{
    if (stat_ndead)
        p_glDeleteBuffers(stat_ndead, stat_dead), stat_ndead = 0;
}
#else
#define draw_vb 0u
#define draw_ib 0u
#endif

#ifdef SR2_FAST_INACCURACY
/* `ring` (options.txt, off by default; 2026-11-13): a draw's vertices and indices copied as they
 * are, each in one block, into memory the GPU reads in place (gl_host_ring: the Vita's ring of
 * 8 frame slices), bound as two buffer objects' contents and drawn with glDrawElements from
 * them: vitaGL then copies nothing and scans no index (both arrays are buffer objects). Not
 * taken (the client arrays as before) when the frame's slice is full. Replaces `vscratch`
 * (run35: vitaGL's pool is uncached, and unfolding the indices wrote more). */
static int ring_on(void)
{
    static int on = -1;
    if (on < 0) {
        on = hal_option("ring", 0) != 0;
        fprintf(stderr, "[gfx] vertices %s\n", on ? "copied into a ring the GPU reads in place (ring)" : "as client arrays (ring=0, the default)");
    }
    return on;
}

static int ring_draw(int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni, GLsizei vs, int lit)
{
    static const GLenum MODE[] = { GL_TRIANGLES, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
    static GLuint rvb, rib;
    static unsigned long n_draws;
    if (!ring_on() || !v || nv <= 0 || (idx && ni <= 0))
        return 0;
    const size_t vb = (size_t)nv * (size_t)vs, ib = idx ? (size_t)ni * 2 : 0;
    void *pv = gl_host_ring(vb);
    if (!pv)
        return 0;
    memcpy(pv, v, vb);
    if (!rvb)
        p_glGenBuffers(1, &rvb), p_glGenBuffers(1, &rib);
    p_glBindBuffer(GL_ARRAY_BUFFER, rvb);
    if (!gl_host_ring_bind(GL_ARRAY_BUFFER, pv))
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vb, pv, GL_STREAM_DRAW);
    void *pi = NULL;
    if (idx) {                                  /* after the vertices' bind: Linux reuses one block */
        pi = gl_host_ring(ib);
        if (!pi) {
            p_glBindBuffer(GL_ARRAY_BUFFER, 0);
            return 0;                           /* the client arrays (they set their own pointers) */
        }
        memcpy(pi, idx, ib);
    }
#define OFF(f) ((const void *)offsetof(hal_vertex, f))
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, vs, OFF(x));
    p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, OFF(diffuse));
    p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, OFF(specular));
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, vs, OFF(u));
    p_glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, vs, OFF(fog));
#undef OFF
    if (lit)
        p_glVertexAttribPointer(A_NRM, 3, GL_FLOAT, GL_FALSE, vs, (const void *)offsetof(hal_lit_vertex, n));
    p_glBindBuffer(GL_ARRAY_BUFFER, 0);         /* the attributes keep it */
    if (idx) {
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rib);
        if (!gl_host_ring_bind(GL_ELEMENT_ARRAY_BUFFER, pi))
            p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ib, pi, GL_STREAM_DRAW);
        glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, NULL);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    } else
        glDrawArrays(MODE[prim], 0, nv);
    if (lit)
        p_glDisableVertexAttribArray(A_NRM);
    n_draws++;
    if (!(n_draws & (n_draws - 1)) && n_draws >= 1024)
        fprintf(stderr, "[gfx] ring: %lu draws\n", n_draws);
    return 1;
}
#endif

static void draw_now(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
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
        for (int a = A_POS; a <= A_FOG; a++)
            p_glEnableVertexAttribArray((GLuint)a);
        gc.tex = 0;
        gc.valid = 1;
    }
    if (full)
        (void)draw_fb();                        /* ox, oy for this frame's target */
    if (s->xform == 1)
        frame_3d = 1;
    if (full || gc.vp[0] != ox || gc.vp[1] != oy || gc.vp[2] != (int)tw || gc.vp[3] != (int)th) {
        glViewport(ox, oy, tw, th);
        gc.vp[0] = ox, gc.vp[1] = oy, gc.vp[2] = (int)tw, gc.vp[3] = (int)th;
    }
    int sc[4] = { s->vp_x + ox, (int)th - s->vp_y - s->vp_h + oy, s->vp_w, s->vp_h };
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
        int16_t mag = s->tex_linear_mag && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST;
        int16_t min = s->tex_linear_min && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST;
#ifdef SR2_FAST_INACCURACY
        if (tex_mip[t] && min == GL_LINEAR)
            min = mip_mode() == 2 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST;
#endif
        int16_t wrap = s->tex_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        int16_t *tp = tex_param[t];
        if (tp[0] != mag)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag), tp[0] = mag;
        if (tp[1] != min) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min), tp[1] = min;
#ifdef SR2_FAST_INACCURACY
            if (min != GL_NEAREST && aniso_on())
                gl_host_tex_aniso();
#endif
        }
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
    if (s->xform == 1) {
        for (int r = 0; r < 4; r++)
            set_u(U_XR0 + r, 4, s->xr[r][0], s->xr[r][1], s->xr[r][2], s->xr[r][3]);
        set_u(U_XFOG, 4, s->xfog[0], s->xfog[1], s->xfog[2], s->xfog[3]);
    } else if (s->xform == 2)
        set_u(U_XTL, 4, s->xtl[0], s->xtl[1], s->xtl[2], s->xtl[3]);
    /* MGameGL's lighting by the GPU (hal.h hal_light): only a program of its
     * own case has it; the normals follow the vertices (a sixth attribute) */
    const hal_light *L = s->light && s->xform == 1 ? s->light : NULL;
    if (L && P == &mainp) {
        static int said;
        if (!said++)
            fprintf(stderr, "[gfx] a lit draw without its program (shader_variants=0, or it did not build): colours wrong\n");
        L = NULL;
    }
    if (L) {
        set_u(U_LDIR, 4, L->dir[0], L->dir[1], L->dir[2], 0);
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
        if (L->n) {                             /* each array sent only when it changed, as set_u */
            const float *arr[L_N] = { &L->lp[0][0], &L->ld[0][0], &L->lc[0][0], &L->lr[0][0], &L->lf[0][0] };
            scene_prog *Pw = (scene_prog *)P;
            for (int k = 0; k < L_N; k++)
                if (P->larr[k] >= 0 && (!P->lok[k] || memcmp(P->lv[k], arr[k], sizeof P->lv[k]))) {
                    p_glUniform4fv(P->larr[k], HAL_LIGHTS_MAX, arr[k]);
                    memcpy(Pw->lv[k], arr[k], sizeof Pw->lv[k]);
                    Pw->lok[k] = 1;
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
    if (draw_vb) {                              /* a static draw: from its GPU buffers, no copy */
        p_glBindBuffer(GL_ARRAY_BUFFER, draw_vb);
#define OFF(f) ((const void *)offsetof(hal_vertex, f))
        p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, vs, OFF(x));
        p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, OFF(diffuse));
        p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, OFF(specular));
        p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, vs, OFF(u));
        p_glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, vs, OFF(fog));
#undef OFF
        if (L)
            p_glVertexAttribPointer(A_NRM, 3, GL_FLOAT, GL_FALSE, vs, (const void *)offsetof(hal_lit_vertex, n));
        p_glBindBuffer(GL_ARRAY_BUFFER, 0);     /* the attributes keep it; the next draws set theirs */
        if (draw_ib) {
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, draw_ib);
            glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, NULL);
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        } else
            glDrawArrays(MODE[prim], 0, nv);
        if (L)
            p_glDisableVertexAttribArray(A_NRM);
        return;
    }
#endif
#ifdef SR2_FAST_INACCURACY
    if (ring_draw(prim, v, nv, idx, ni, vs, L != NULL))
        return;
#endif
    const hal_lit_vertex *lv = (const hal_lit_vertex *)(const void *)v;
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, vs, &v->x);
    p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, &v->diffuse);
    p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, &v->specular);
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, vs, &v->u);
    p_glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, vs, &v->fog);
    if (L)
        p_glVertexAttribPointer(A_NRM, 3, GL_FLOAT, GL_FALSE, vs, lv->n);
    if (idx)
        glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, idx);
    else
        glDrawArrays(MODE[prim], 0, nv);
    if (L)
        p_glDisableVertexAttribArray(A_NRM);
}

#include "gfx_gl/batch.c"

#ifdef SR2_FAST_INACCURACY
/* On by default with static_min=256 (2026-11-13, runs 28-32, champ10_1, vsync=0, the same
 * package): every frozen mesh in its buffer made core 1 wait 3.6-4.2 ms in the swap (its draws
 * never merged); with the meshes under 256 vertices copied and merged again, the wait is gone
 * (0.55-0.64 ms, as with static_vbo=0) and core 1 is 0.23-0.26 ms a frame less busy than
 * without buffers (study/vita-optimisation.md « run32 »). */
static int static_on(void)
{
    static int on = -1;
    if (on < 0) {
        on = hal_option("static_vbo", 1) != 0;
        fprintf(stderr, "[gfx] frozen meshes %s\n", on ? "drawn from GPU buffers of their own (static_vbo, the default)" : "copied at each draw (static_vbo=0)");
    }
    return on;
}

void gfxgl_static_free(int id)
{
    if (id <= 0 || id >= GFX_STATIC_MAX || !stat_buf[id].vb || !current())
        return;
    if (stat_ndead + 2 > (int)(sizeof stat_dead / sizeof stat_dead[0]))
        FLUSH_HELD();                           /* the list full: drawn, then deleted (rare) */
    stat_dead[stat_ndead++] = stat_buf[id].vb;
    if (stat_buf[id].ib)
        stat_dead[stat_ndead++] = stat_buf[id].ib;
    if (!held_pending())
        static_reap();                          /* nothing held reads them */
    stat_buf[id].vb = stat_buf[id].ib = 0, stat_buf[id].ver = 0;
}

int gfxgl_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                      const uint16_t *idx, int ni)
{
    if (!static_on() || id <= 0 || id >= GFX_STATIC_MAX || !ver || nv <= 0 || !current())
        return 0;
    /* `static_min` (2026-11-13, runs 28-30: 2b's GPU wait while its frozen draws are never
     * merged): a mesh of fewer vertices is copied and merged as with static_vbo=0; the big
     * ones, whose copy is what costs core 1, keep their buffers */
    static int smin = -1;
    static unsigned long n_static, n_small;
    if (smin < 0) {
        smin = hal_option("static_min", 256);
        fprintf(stderr, "[gfx] frozen meshes under %d vertices copied and merged (static_min)\n", smin);
    }
    const int small = nv < smin;
    n_small += small, n_static += !small;
    if (!((n_static + n_small) & (n_static + n_small - 1)) && n_static + n_small >= 1024)
        fprintf(stderr, "[gfx] frozen draws: %lu from their buffers, %lu under static_min copied\n", n_static, n_small);
    if (small)
        return 0;
    const size_t vs = s->light ? sizeof(hal_lit_vertex) : sizeof(hal_vertex);
    /* `static_mem` (a test, 2026-11-13: what the swap waits for with static_vbo=1): 0 the
     * buffers as GL_STATIC_DRAW (vitaGL: its CDRAM heap first, beside the textures and the
     * framebuffers), 1 as GL_DYNAMIC_DRAW (its RAM heap first; no scratch in this vitaGL) */
    static GLenum usage;
    if (!usage) {
        usage = hal_option("static_mem", 0) == 1 ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
        fprintf(stderr, "[gfx] frozen meshes' buffers: %s (static_mem)\n", usage == GL_STATIC_DRAW ? "GL_STATIC_DRAW, CDRAM first" : "GL_DYNAMIC_DRAW, RAM first");
    }
    if (stat_buf[id].ver != ver) {              /* new, or its vertices changed: uploaded once */
        gfxgl_static_free(id);
        p_glGenBuffers(1, &stat_buf[id].vb);
        p_glBindBuffer(GL_ARRAY_BUFFER, stat_buf[id].vb);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * vs), v, usage);
        p_glBindBuffer(GL_ARRAY_BUFFER, 0);
        if (idx && ni > 0) {
            p_glGenBuffers(1, &stat_buf[id].ib);
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, stat_buf[id].ib);
            p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * 2), idx, usage);
            p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
        stat_buf[id].ver = ver;
        static unsigned long ups;
        ++ups;
        if (!(ups & (ups - 1)))
            fprintf(stderr, "[gfx] %lu frozen meshes uploaded to GPU buffers\n", ups);
    }
    static_draw(s, prim, stat_buf[id].vb, stat_buf[id].ib, nv, idx && ni > 0 ? ni : 0);
    return 1;
}
#endif

void gfxgl_read(uint8_t *rgba)
{
    FLUSH_HELD();
    if (!current()) {
        memset(rgba, 0, (size_t)tw * th * 4);
        return;
    }
    forget();
    const GLuint fb = draw_fb();
    if (fb == 0 && gl_host_direct() == 2) {     /* (not in a menu: those frames keep the object) */     /* on the display, multisampled: not read back */
        static int said;
        if (!said++)
            fprintf(stderr, "[gfx] the picture is drawn on the display: a read back gives black\n");
        memset(rgba, 0, (size_t)tw * th * 4);
        return;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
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
        gl_host_swap();
        PROF_END(PROF_B_SWAP, t_swap0);
        int ww = (int)tw, wh = (int)th;         /* the next frame's bars black (the game clears its own part) */
        gl_host_size(&ww, &wh);
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, ww, wh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        forget();
        return;
    }
    PROF_BEGIN(t_blit);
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
    p_glUseProgram(blit_prog);
    glBindTexture(GL_TEXTURE_2D, target);
    p_glUniform1i(u_blit_tex, 0);
    p_glDisableVertexAttribArray(A_DIFF);   /* the last draw's arrays are gone */
    p_glDisableVertexAttribArray(A_SPEC);
    p_glDisableVertexAttribArray(A_FOG);
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), QUAD);
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), QUAD + 4);
    if (!PROF_ABL(PROF_ABL_NOBLIT))
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    PROF_END(PROF_B_BLIT, t_blit);
    PROF_BEGIN(t_swap);
    gl_host_swap();
    PROF_END(PROF_B_SWAP, t_swap);
}
