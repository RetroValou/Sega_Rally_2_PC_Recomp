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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gl_host.h"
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
uint32_t hal_gfx_w = 640, hal_gfx_h = 480;   /* the render target's size (hal.h) */

/* the colour texture and the depth buffer at the current size */
static void target_storage(void)
{
    glBindTexture(GL_TEXTURE_2D, target);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)HAL_GFX_W, (GLsizei)HAL_GFX_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glBindRenderbuffer(GL_RENDERBUFFER, depth);
    p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, (GLsizei)HAL_GFX_W, (GLsizei)HAL_GFX_H);
}
static GLint u_tex, u_has_tex, u_tex_alpha, u_blend, u_ckey, u_spec, u_fog, u_fog_color, u_fog_range, u_blit_tex;

#define MAX_TEX 4096
static GLuint textures[MAX_TEX];        /* hal id -> GL name; id 0 unused */
static uint8_t tex_alpha[MAX_TEX];      /* the texture has non-opaque texels (the format has alpha) */

enum { A_POS, A_DIFF, A_SPEC, A_UV, A_FOG };

static const char *VS =
    "attribute vec4 a_pos; attribute vec4 a_diff; attribute vec4 a_spec; attribute vec2 a_uv; attribute float a_fog;\n"
    "varying vec4 v_diff; varying vec4 v_spec; varying vec2 v_uv; varying float v_fog;\n"
    "void main() { gl_Position = a_pos; v_diff = a_diff.bgra; v_spec = a_spec.bgra; v_uv = a_uv; v_fog = a_fog; }\n";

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
    u_tex = p_glGetUniformLocation(prog, "u_tex");
    u_has_tex = p_glGetUniformLocation(prog, "u_has_tex");
    u_tex_alpha = p_glGetUniformLocation(prog, "u_tex_alpha");
    u_blend = p_glGetUniformLocation(prog, "u_blend");
    u_ckey = p_glGetUniformLocation(prog, "u_ckey");
    u_spec = p_glGetUniformLocation(prog, "u_spec");
    u_fog = p_glGetUniformLocation(prog, "u_fog");
    u_fog_color = p_glGetUniformLocation(prog, "u_fog_color");
    u_fog_range = p_glGetUniformLocation(prog, "u_fog_range");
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

int hal_gfx_ready(void)
{
    return current() ? 0 : -1;
}

void hal_gfx_resize(uint32_t w, uint32_t h)
{
    if ((w == HAL_GFX_W && h == HAL_GFX_H) || !w || !h || w > 8192 || h > 8192)
        return;
    fprintf(stderr, "[gfx] the picture at %ux%u\n", w, h);
    hal_gfx_w = w, hal_gfx_h = h;
    gl_host_picture(w, h);
    if (state == 1 && gl_host_current())
        target_storage();
}

int hal_gfx_texture(int id, int w, int h, const uint8_t *rgba)
{
    if (!current())
        return id;
    if (id <= 0) {
        for (id = 1; id < MAX_TEX && textures[id]; id++)
            ;
        if (id == MAX_TEX) {
            fprintf(stderr, "[gfx] more than %d textures\n", MAX_TEX);
            return 0;
        }
        glGenTextures(1, &textures[id]);
    }
    int alpha = 0;
    for (int i = 0; i < w * h && !alpha; i++)
        alpha = rgba[4 * i + 3] != 255;
    tex_alpha[id] = (uint8_t)alpha;
    glBindTexture(GL_TEXTURE_2D, textures[id]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return id;
}

void hal_gfx_texture_free(int id)
{
    if (id > 0 && id < MAX_TEX && textures[id] && current()) {
        glDeleteTextures(1, &textures[id]);
        textures[id] = 0;
    }
}

void hal_gfx_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z)
{
    if (!current())
        return;
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, HAL_GFX_W, HAL_GFX_H);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x1, HAL_GFX_H - y2, x2 - x1, y2 - y1);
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

void hal_gfx_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni)
{
    static const GLenum MODE[] = { GL_TRIANGLES, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
    if (!current() || prim < 1 || prim > 6 || PROF_ABL(PROF_ABL_NODRAW))
        return;
#ifdef SR2_PROF
    prof_variant();
#endif
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, HAL_GFX_W, HAL_GFX_H);
    glEnable(GL_SCISSOR_TEST);
    if (PROF_ABL(PROF_ABL_TINY))
        glScissor(0, 0, 1, 1);
    else
        glScissor(s->vp_x, HAL_GFX_H - s->vp_y - s->vp_h, s->vp_w, s->vp_h);
    glDepthRange(s->z_min, s->z_max);
    p_glUseProgram(prog);
    /* SR2_GFX_FAULT=notex: every draw untextured, a fault on purpose that the
     * shot comparison must catch (docs/testing: the deliberate fault) */
    static int notex = -1;
    if (notex < 0) {
        const char *f = getenv("SR2_GFX_FAULT");
        notex = f && !strcmp(f, "notex");
    }
    int t = !notex && s->texture > 0 && s->texture < MAX_TEX && textures[s->texture] && !PROF_ABL(PROF_ABL_NOTEX) ? s->texture : 0;
    p_glUniform1f(u_has_tex, t ? 1.0f : 0.0f);
    if (t) {
        glBindTexture(GL_TEXTURE_2D, textures[t]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s->tex_linear_mag && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s->tex_linear_min && !PROF_ABL(PROF_ABL_NEAREST) ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, s->tex_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, s->tex_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        p_glUniform1i(u_tex, 0);
        p_glUniform1f(u_tex_alpha, tex_alpha[t] ? 1.0f : 0.0f);
    }
    p_glUniform1f(u_blend, (float)s->tex_blend);
    p_glUniform1f(u_ckey, s->colorkey ? 1.0f : 0.0f);
    p_glUniform1f(u_spec, s->specular ? 1.0f : 0.0f);
    p_glUniform1f(u_fog, PROF_ABL(PROF_ABL_NOFOG) ? 0.0f : (float)s->fog);
    p_glUniform4f(u_fog_color, (float)(s->fog_color >> 16 & 255) / 255.0f, (float)(s->fog_color >> 8 & 255) / 255.0f,
                  (float)(s->fog_color & 255) / 255.0f, 1.0f);
    p_glUniform2f(u_fog_range, s->fog_start, s->fog_end);
    if (s->blend && !PROF_ABL(PROF_ABL_NOBLEND)) {
        glEnable(GL_BLEND);
        glBlendFunc(blend_factor(s->src_blend), blend_factor(s->dst_blend));
    } else
        glDisable(GL_BLEND);
    if (s->z_test) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(CMP[s->z_func <= 8 ? s->z_func : 0]);
    } else
        glDisable(GL_DEPTH_TEST);
    glDepthMask(s->z_write ? GL_TRUE : GL_FALSE);
    /* clockwise as seen on the screen: the picture is shown the right way
     * up, so Direct3D's counter-clockwise is ours (y down there, y up here
     * flips both the coordinates and the viewer) */
    if (s->cull) {
        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        glCullFace(s->cull == 2 ? GL_FRONT : GL_BACK);
    } else
        glDisable(GL_CULL_FACE);
    for (int a = A_POS; a <= A_FOG; a++)
        p_glEnableVertexAttribArray((GLuint)a);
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

void hal_gfx_read(uint8_t *rgba)
{
    if (!current()) {
        memset(rgba, 0, (size_t)HAL_GFX_W * HAL_GFX_H * 4);
        return;
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, (GLsizei)HAL_GFX_W, (GLsizei)HAL_GFX_H, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    /* GL's rows go up from the bottom: the caller's go down */
    static uint8_t *row;
    static size_t row_size;
    size_t n = (size_t)HAL_GFX_W * 4;
    if (row_size < n) {
        free(row);
        row = malloc(n);
        row_size = row ? n : 0;
    }
    for (uint32_t y = 0; row && y < HAL_GFX_H / 2; y++) {
        uint8_t *a = rgba + (size_t)y * n, *b = rgba + (size_t)(HAL_GFX_H - 1 - y) * n;
        memcpy(row, a, n);
        memcpy(a, b, n);
        memcpy(b, row, n);
    }
}

void hal_gfx_write(const uint8_t *rgba)
{
    static GLuint tex;
    static const float QUAD[] = { -1, 1, 0, 1, 0, 0,  1, 1, 0, 1, 1, 0,  -1, -1, 0, 1, 0, 1,  1, -1, 0, 1, 1, 1 };
    if (!current())
        return;
    if (!tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, HAL_GFX_W, HAL_GFX_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, HAL_GFX_W, HAL_GFX_H);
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

void hal_gfx_present(void)
{
    static const float QUAD[] = { -1, -1, 0, 1, 0, 0,  1, -1, 0, 1, 1, 0,  -1, 1, 0, 1, 0, 1,  1, 1, 0, 1, 1, 1 };
    if (!current())
        return;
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
    int ww = (int)HAL_GFX_W, wh = (int)HAL_GFX_H;
    gl_host_size(&ww, &wh);
    /* the picture, at its own aspect, as large as the window allows, centred */
    int w = ww, h = (int)((int64_t)ww * HAL_GFX_H / HAL_GFX_W);
    if (h > wh) {
        h = wh;
        w = (int)((int64_t)wh * HAL_GFX_W / HAL_GFX_H);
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
