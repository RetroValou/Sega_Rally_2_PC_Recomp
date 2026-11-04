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
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate)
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
static GLint u_tex, u_has_tex, u_tex_alpha, u_blend, u_ckey, u_spec, u_fog, u_fog_color, u_fog_range, u_blit_tex;
static GLint u_xmode, u_xr[4], u_xfog, u_xtl;      /* the positions' transform (hal.h, xform) */

#define MAX_TEX GFXGL_MAX_TEX
static GLuint textures[MAX_TEX];        /* hal id -> GL name; id 0 unused */
static uint8_t tex_alpha[MAX_TEX];      /* the texture has non-opaque texels (the format has alpha) */

/* The GL state a draw leaves, so that the next draw only sets what differs
 * (owner, 2026-11-02: vitaGL is the bottleneck at 16:9). The same state at
 * every draw as setting it all, so the same picture. On vitaGL above all:
 * glUseProgram marks every uniform dirty, so a draw that called it reserved
 * and copied both uniform buffers again. Anything else that sets state
 * (clear, read, write, present, texture uploads, the probe's shader) calls
 * forget(), and the next draw sets everything again; a texture's upload,
 * release or the target's storage only change the texture bound. Texture
 * parameters belong to the texture: kept per texture, forgotten when it is
 * uploaded or released. */
enum { U_HAS_TEX, U_TEX_ALPHA, U_BLEND, U_CKEY, U_SPEC, U_FOG, U_FOG_COLOR, U_FOG_RANGE,
       U_XMODE, U_XR0, U_XR1, U_XR2, U_XR3, U_XFOG, U_XTL, U_N };
static struct {
    int valid;
    GLuint tex;
    int vp[4], sc[4];
    float zr[2];
    int blend, bsrc, bdst, ztest, zfunc, zmask, cull, cullface;
} gc;
static struct { uint8_t ok[U_N]; float v[U_N][4]; } uc;   /* the main program's uniforms, each once set */
static int16_t tex_param[MAX_TEX][3];                       /* mag, min, wrap: -1 unknown */

/* the held opaque draws (SR2_FAST_INACCURACY), drawn before anything else */
#ifdef SR2_FAST_INACCURACY
static void flush_held(void);
#define FLUSH_HELD() flush_held()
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

static void set_u(int which, GLint loc, int n, float a, float b, float c, float d)
{
    float v[4] = { a, b, c, d };
    if (uc.ok[which] && !memcmp(uc.v[which], v, sizeof v))
        return;
    memcpy(uc.v[which], v, sizeof v);
    uc.ok[which] = 1;
    if (n == 1)
        p_glUniform1f(loc, a);
    else if (n == 2)
        p_glUniform2f(loc, a, b);
    else
        p_glUniform4f(loc, a, b, c, d);
}

enum { A_POS, A_DIFF, A_SPEC, A_UV, A_FOG };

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

/* the main program's uniforms (looked up again by the probe's "nodiscard" ablation) */
static void main_uniforms(void)
{
    memset(uc.ok, 0, sizeof uc.ok);
    gc.valid = 0;
    u_tex = p_glGetUniformLocation(prog, "u_tex");
    u_has_tex = p_glGetUniformLocation(prog, "u_has_tex");
    u_tex_alpha = p_glGetUniformLocation(prog, "u_tex_alpha");
    u_blend = p_glGetUniformLocation(prog, "u_blend");
    u_ckey = p_glGetUniformLocation(prog, "u_ckey");
    u_spec = p_glGetUniformLocation(prog, "u_spec");
    u_fog = p_glGetUniformLocation(prog, "u_fog");
    u_fog_color = p_glGetUniformLocation(prog, "u_fog_color");
    u_fog_range = p_glGetUniformLocation(prog, "u_fog_range");
    u_xmode = p_glGetUniformLocation(prog, "u_xmode");
    u_xr[0] = p_glGetUniformLocation(prog, "u_xr0");
    u_xr[1] = p_glGetUniformLocation(prog, "u_xr1");
    u_xr[2] = p_glGetUniformLocation(prog, "u_xr2");
    u_xr[3] = p_glGetUniformLocation(prog, "u_xr3");
    u_xfog = p_glGetUniformLocation(prog, "u_xfog");
    u_xtl = p_glGetUniformLocation(prog, "u_xtl");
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

void gfxgl_texture(int id, int w, int h, const uint8_t *rgba)   /* id: 1..GFXGL_MAX_TEX-1, gfx_thread.c's */
{
    FLUSH_HELD();
    if (!current() || id <= 0 || id >= MAX_TEX)
        return;
    if (!textures[id])
        glGenTextures(1, &textures[id]);
    int alpha = 0;
    for (int i = 0; i < w * h && !alpha; i++)
        alpha = rgba[4 * i + 3] != 255;
    tex_alpha[id] = (uint8_t)alpha;
    forget_texture(id);
    glBindTexture(GL_TEXTURE_2D, textures[id]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

void gfxgl_texture_free(int id)
{
    FLUSH_HELD();
    if (id > 0 && id < MAX_TEX && textures[id] && current()) {
        glDeleteTextures(1, &textures[id]);
        textures[id] = 0;
        forget_texture(id);
    }
}

void gfxgl_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z)
{
    FLUSH_HELD();
    if (!current())
        return;
    forget();
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, tw, th);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x1, th - y2, x2 - x1, y2 - y1);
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

/* The vertices a job writes for its draw: in the platform's GPU-visible
 * scratch memory when it has some (the Vita: vitaGL's own pool, which it
 * would otherwise copy them into at the draw), drawn from there through a
 * buffer object pointed at them (vglBufferData), the indices likewise: no
 * copy between the job's loop and the GPU. The held draws keep the pointers.
 * Elsewhere, client arrays as before. */
static const hal_vertex *space_v;                           /* the space given out for the next draw */

hal_vertex *gfxgl_vertex_space(int nv)
{
    hal_vertex *v = nv > 0 && current() ? (hal_vertex *)gl_host_scratch((size_t)nv * sizeof *v) : NULL;
    space_v = v;
    return v;
}

static void draw_now(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni,
                     int mapped)
{
    static const GLenum MODE[] = { GL_TRIANGLES, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
    if (!current() || prim < 1 || prim > 6 || PROF_ABL(PROF_ABL_NODRAW))
        return;
#ifdef SR2_PROF
    prof_variant();
#endif
    int full = !gc.valid;
    if (full) {                         /* after anything else: the draw's whole state */
        p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glEnable(GL_SCISSOR_TEST);
        p_glUseProgram(prog);
        p_glUniform1i(u_tex, 0);
        for (int a = A_POS; a <= A_FOG; a++)
            p_glEnableVertexAttribArray((GLuint)a);
        gc.tex = 0;
        gc.valid = 1;
    }
    if (full || gc.vp[0] || gc.vp[1] || gc.vp[2] != (int)tw || gc.vp[3] != (int)th) {
        glViewport(0, 0, tw, th);
        gc.vp[0] = gc.vp[1] = 0, gc.vp[2] = (int)tw, gc.vp[3] = (int)th;
    }
    int sc[4] = { s->vp_x, (int)th - s->vp_y - s->vp_h, s->vp_w, s->vp_h };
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
    set_u(U_HAS_TEX, u_has_tex, 1, t ? 1.0f : 0.0f, 0, 0, 0);
    if (t) {
        if (gc.tex != textures[t]) {
            glBindTexture(GL_TEXTURE_2D, textures[t]);
            gc.tex = textures[t];
        }
        int16_t mag = s->tex_linear_mag && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST;
        int16_t min = s->tex_linear_min && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST;
        int16_t wrap = s->tex_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        int16_t *tp = tex_param[t];
        if (tp[0] != mag)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag), tp[0] = mag;
        if (tp[1] != min)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min), tp[1] = min;
        if (tp[2] != wrap) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
            tp[2] = wrap;
        }
        set_u(U_TEX_ALPHA, u_tex_alpha, 1, tex_alpha[t] ? 1.0f : 0.0f, 0, 0, 0);
    }
    set_u(U_BLEND, u_blend, 1, (float)s->tex_blend, 0, 0, 0);
    set_u(U_CKEY, u_ckey, 1, s->colorkey ? 1.0f : 0.0f, 0, 0, 0);
    set_u(U_SPEC, u_spec, 1, s->specular ? 1.0f : 0.0f, 0, 0, 0);
    set_u(U_FOG, u_fog, 1, PROF_ABL(PROF_ABL_NOFOG) ? 0.0f : (float)s->fog, 0, 0, 0);
    set_u(U_FOG_COLOR, u_fog_color, 4, (float)(s->fog_color >> 16 & 255) / 255.0f, (float)(s->fog_color >> 8 & 255) / 255.0f,
          (float)(s->fog_color & 255) / 255.0f, 1.0f);
    set_u(U_FOG_RANGE, u_fog_range, 2, s->fog_start, s->fog_end, 0, 0);
    set_u(U_XMODE, u_xmode, 1, (float)s->xform, 0, 0, 0);
    if (s->xform == 1) {
        for (int r = 0; r < 4; r++)
            set_u(U_XR0 + r, u_xr[r], 4, s->xr[r][0], s->xr[r][1], s->xr[r][2], s->xr[r][3]);
        set_u(U_XFOG, u_xfog, 4, s->xfog[0], s->xfog[1], s->xfog[2], s->xfog[3]);
    } else if (s->xform == 2)
        set_u(U_XTL, u_xtl, 4, s->xtl[0], s->xtl[1], s->xtl[2], s->xtl[3]);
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
#ifdef __vita__
    if (mapped) {
        static GLuint vb, ib;
        if (!vb)
            glGenBuffers(1, &vb), glGenBuffers(1, &ib);
        glBindBuffer(GL_ARRAY_BUFFER, vb);
        vglBufferData(GL_ARRAY_BUFFER, v);
#define OFF(f) ((const void *)offsetof(hal_vertex, f))
        p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, sizeof *v, OFF(x));
        p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, OFF(diffuse));
        p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, OFF(specular));
        p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof *v, OFF(u));
        p_glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, sizeof *v, OFF(fog));
#undef OFF
        glBindBuffer(GL_ARRAY_BUFFER, 0);       /* the attributes keep it; other draws use client arrays */
        if (idx) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            vglBufferData(GL_ELEMENT_ARRAY_BUFFER, idx);
            glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, NULL);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        } else
            glDrawArrays(MODE[prim], 0, nv);
        return;
    }
#else
    (void)mapped;
#endif
    p_glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, sizeof *v, &v->x);
    p_glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, &v->diffuse);
    p_glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, &v->specular);
    p_glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof *v, &v->u);
    p_glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, sizeof *v, &v->fog);
    if (idx)
        glDrawElements(MODE[prim], ni, GL_UNSIGNED_SHORT, idx);
    else
        glDrawArrays(MODE[prim], 0, nv);
}

/* a draw's vertices in the space just given out: its indices copied into the
 * scratch memory too (once, where the GPU reads them); 0 when not */
static int map_draw(const hal_vertex *v, const uint16_t **idx, int ni)
{
    int mapped = v && v == space_v;
    space_v = NULL;
    if (!mapped || !*idx)
        return mapped;
    uint16_t *mi = (uint16_t *)gl_host_scratch((size_t)ni * sizeof *mi);
    if (!mi)
        return 0;                       /* the vertices stay readable: drawn as client arrays */
    memcpy(mi, *idx, (size_t)ni * sizeof *mi);
    *idx = mi;
    return 1;
}

#ifdef SR2_FAST_INACCURACY
/* Opaque draws sorted by texture (owner, 2026-11-02, --fast-inaccuracy only:
 * the order changes, so pixels where two opaque draws meet at the same depth
 * may differ). A run of consecutive draws with no blending, the depth test
 * LESS or LESSEQUAL and depth writes on is held back, then drawn sorted by
 * texture, in their own order within one texture. Any other draw, and any
 * other call here (clear, read, write, present, a texture's upload or
 * release, a resize), draws the run first. */
enum { HELD_MAX = 2048 };
typedef struct {
    hal_draw_state s;
    int prim, nv, ni, order;
    size_t v, i;
    const hal_vertex *mv;               /* mapped: the vertices and indices where they are, not copied */
    const uint16_t *mi;
} held_draw;
static held_draw held[HELD_MAX];
static int n_held;
static hal_vertex *held_v;
static uint16_t *held_i;
static size_t cap_v, cap_i, used_v, used_i;

static int sortable(const hal_draw_state *s)
{
    return !s->blend && s->z_test && s->z_write && (s->z_func == 2 || s->z_func == 4);
}

static int by_texture(const void *a, const void *b)
{
    const held_draw *x = a, *y = b;
    if (x->s.texture != y->s.texture)
        return x->s.texture < y->s.texture ? -1 : 1;
    return x->order - y->order;
}

static void flush_held(void)
{
    if (!n_held)
        return;
    qsort(held, (size_t)n_held, sizeof *held, by_texture);
    for (int k = 0; k < n_held; k++) {
        const held_draw *h = &held[k];
        if (h->mv)
            draw_now(&h->s, h->prim, h->mv, h->nv, h->mi, h->ni, 1);
        else
            draw_now(&h->s, h->prim, held_v + h->v, h->nv, h->ni ? held_i + h->i : NULL, h->ni, 0);
    }
    n_held = 0, used_v = used_i = 0;
}

static int grow(void **p, size_t *cap, size_t need, size_t size)
{
    if (need <= *cap)
        return 1;
    size_t c = *cap ? *cap : 4096;
    while (c < need)
        c *= 2;
    void *q = realloc(*p, c * size);
    if (!q)
        return 0;
    *p = q, *cap = c;
    return 1;
}

void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    int mapped = map_draw(v, &idx, ni);
    if (!sortable(s) || nv <= 0) {
        flush_held();
        draw_now(s, prim, v, nv, idx, ni, mapped);
        return;
    }
    if (n_held == HELD_MAX)
        flush_held();
    size_t nidx = idx ? (size_t)ni : 0;
    if (mapped) {
        held_draw *h = &held[n_held++];
        h->s = *s, h->prim = prim, h->nv = nv, h->ni = (int)nidx, h->order = n_held - 1;
        h->mv = v, h->mi = idx;
        return;
    }
    if (!grow((void **)&held_v, &cap_v, used_v + (size_t)nv, sizeof *held_v) ||
        !grow((void **)&held_i, &cap_i, used_i + nidx, sizeof *held_i)) {
        flush_held();
        draw_now(s, prim, v, nv, idx, ni, 0);
        return;
    }
    held_draw *h = &held[n_held];
    h->s = *s, h->prim = prim, h->nv = nv, h->ni = (int)nidx, h->order = n_held;
    h->v = used_v, h->i = used_i, h->mv = NULL, h->mi = NULL;
    memcpy(held_v + used_v, v, (size_t)nv * sizeof *v);
    if (nidx)
        memcpy(held_i + used_i, idx, nidx * sizeof *idx);
    used_v += (size_t)nv, used_i += nidx;
    n_held++;
}
#else
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    int mapped = map_draw(v, &idx, ni);
    draw_now(s, prim, v, nv, idx, ni, mapped);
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
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, (GLsizei)tw, (GLsizei)th, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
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
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, tw, th);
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
