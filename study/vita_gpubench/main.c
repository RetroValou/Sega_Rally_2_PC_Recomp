/* vita_gpubench — vitaGL and the GPU on the PS Vita, apart from the game (owner, 2026-11-20: « un
 * build spécial juste pour comprendre vitagl et le gpu », with the settings the port uses). Nothing
 * of the game is in it: its meshes are made up here. It answers two questions before the frozen
 * meshes go into GPU buffers again (platform/vita/docs/performance-facts.md §4g, §4s (e)):
 *
 *  A. Why did `static_vbo` (removed 2026-11-15) draw one-frame nonsense polygons? Each mode below
 *     draws the same frames (big meshes whose contents change now and then, small ones as client
 *     arrays between them, as the port's batch does), each a different way; every frame's picture
 *     is read back three frames later from a ring of four render targets (a read of a target not
 *     in use does not make vitaGL wait for the GPU: framebuffers.c) and its checksum compared with
 *     the reference mode's (client arrays, glFinish every frame). A mode whose frames differ broke
 *     something; mode 1 (client arrays without glFinish) is the control of the read-back itself.
 *  B. What the client arrays cost core 1 against GPU buffers: the time of a draw on this thread
 *     (vitaGL copies the arrays inside the call) by size, and the frame's GPU time.
 *
 * The port's settings (platform/vita/system/hal_vita.c hal_init, main.c): the same vitaGL (extern/vitagl,
 * the release profile), the same pool sizes, garbage collector on core 2, 2 display buffers, no
 * MSAA, a 960x544 RGBA target with a 16-bit depth buffer drawn through a framebuffer object, the
 * clocks 444/222/222/166 MHz, the drawing thread on core 1, vsync off (the measuring builds').
 * Run 2 adds part C (below): static_vbo with what the port had and run 1 did not.
 * Results: ux0:data/sr2/gpubench.txt, one line each, flushed at once (a mode that crashes leaves
 * the lines before it). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#include <pthread.h>

/* run 2 (2026-11-20): part C only; run 1 was B then A (gpubench_1.txt) */
#define RUN_A 0
#define RUN_B 0

unsigned int _newlib_heap_size_user = 192 * 1024 * 1024;   /* as the port (main.c) */
int sceUserMainThreadStackSize = 8 * 1024 * 1024;

static FILE *out;
#define LOG(...) do { fprintf(out, __VA_ARGS__); fflush(out); } while (0)
static uint64_t now_us(void) { return sceKernelGetProcessTimeWide(); }

/* ---- the scene ------------------------------------------------------------------------- */
typedef struct {
    float x, y, z, w;
    uint32_t diffuse, specular;
    float u, v;
} vtx;                                          /* the port's hal_vertex in its fast builds: 32 bytes */
_Static_assert(sizeof(vtx) == 32, "vtx");

enum { TW = 960, TH = 544, RW = 320, RH = 256 };  /* the target; the region read back, where the meshes are */
enum { NBIG = 24, NSMALL = 40, BIG_Q = 16, SMALL_Q = 4, PERIOD = 37, FRAMES = 600, RING = 4, LAG = 3 };
#define NV(q) (((q) + 1) * ((q) + 1))
#define NI(q) ((q) * (q) * 6)

static uint32_t hash32(uint32_t a)
{
    a ^= a >> 16, a *= 0x7feb352du, a ^= a >> 15, a *= 0x846ca68bu, a ^= a >> 16;
    return a;
}

/* a grid of q x q quads in tile `tile` of an 8 x 8 layout over the read region, its points
 * jittered by (seed): the contents of a mesh version */
static void make_mesh(vtx *v, int q, int tile, uint32_t seed)
{
    const float rx = 2.0f * RW / TW, ry = 2.0f * RH / TH;      /* the region in clip space, from -1 */
    const float tw = rx / 8, th = ry / 8;
    const float x0 = -1.0f + (float)(tile % 8) * tw, y0 = -1.0f + (float)(tile / 8 % 8) * th;
    for (int j = 0, k = 0; j <= q; j++)
        for (int i = 0; i <= q; i++, k++) {
            const uint32_t h = hash32(seed * 7919u + (uint32_t)k);
            const float jx = ((float)(h & 255) / 255.0f - 0.5f) * 0.6f / (float)q;
            const float jy = ((float)(h >> 8 & 255) / 255.0f - 0.5f) * 0.6f / (float)q;
            v[k].x = x0 + tw * ((float)i / (float)q + (i && i < q ? jx : 0));
            v[k].y = y0 + th * ((float)j / (float)q + (j && j < q ? jy : 0));
            v[k].z = 0.5f, v[k].w = 1.0f;
            v[k].diffuse = 0xff000000u | (hash32(h) & 0xffffffu);
            v[k].specular = hash32(h ^ 0x55u) & 0x3f3f3f3fu;
            v[k].u = (float)i / (float)q, v[k].v = (float)j / (float)q;
        }
}

static void make_idx(uint16_t *x, int q)
{
    int n = 0;
    for (int j = 0; j < q; j++)
        for (int i = 0; i < q; i++) {
            const uint16_t a = (uint16_t)(j * (q + 1) + i), b = (uint16_t)(a + 1), c = (uint16_t)(a + q + 1), d = (uint16_t)(c + 1);
            x[n++] = a, x[n++] = b, x[n++] = c, x[n++] = b, x[n++] = d, x[n++] = c;
        }
}

/* the version of big mesh m at frame k: changes every PERIOD frames, the meshes out of step */
static uint32_t version_of(int m, int k) { return (uint32_t)((k + 7 * m) / PERIOD); }

/* ---- GL ---------------------------------------------------------------------------------- */
enum { A_POS, A_DIFF, A_SPEC, A_UV };
static GLuint prog, fbo[RING], col[RING], dep[RING];
static uint16_t idx_big[NI(BIG_Q)], idx_small[NI(SMALL_Q)];

static const char *VS =
    "attribute vec4 a_pos; attribute vec4 a_diff; attribute vec4 a_spec; attribute vec2 a_uv;\n"
    "varying vec4 v_c;\n"
    "void main() { gl_Position = a_pos; v_c = a_diff.bgra * 0.75 + a_spec.bgra + vec4(a_uv * 0.125, 0.0, 0.0); }\n";
static const char *FS = "varying vec4 v_c;\nvoid main() { gl_FragColor = v_c; }\n";

static GLuint shader(GLenum kind, const char *src)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok)
        LOG("# shader did not compile (kind 0x%x)\n", (unsigned)kind);
    return s;
}

static void gl_setup(void)
{
    /* hal_init's calls and sizes */
    vglSetupRuntimeShaderCompiler(SHARK_OPT_UNSAFE, GL_TRUE, GL_TRUE, GL_TRUE);
    vglSetVDMBufferSize(2048u * 1024u);
    vglSetVertexBufferSize(8192u * 1024u);
    vglSetFragmentBufferSize(2048u * 1024u);
    vglSetUSSEBufferSize(128u * 1024u);
    vglSetParamBufferSize(16u * 1024u * 1024u);
    vglSetupGarbageCollector(0x10000100, SCE_KERNEL_CPU_MASK_USER_2);
    vglSetDisplayBufferCount(2);
    vglInitExtended(0, TW, TH, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    vglWaitVblankStart(GL_FALSE);
    prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER, VS));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER, FS));
    glBindAttribLocation(prog, A_POS, "a_pos");
    glBindAttribLocation(prog, A_DIFF, "a_diff");
    glBindAttribLocation(prog, A_SPEC, "a_spec");
    glBindAttribLocation(prog, A_UV, "a_uv");
    glLinkProgram(prog);
    glUseProgram(prog);
    for (int a = A_POS; a <= A_UV; a++)
        glEnableVertexAttribArray((GLuint)a);
    for (int r = 0; r < RING; r++) {                /* the port's target: RGBA texture + 16-bit depth */
        glGenTextures(1, &col[r]);
        glBindTexture(GL_TEXTURE_2D, col[r]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TW, TH, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glGenRenderbuffers(1, &dep[r]);
        glBindRenderbuffer(GL_RENDERBUFFER, dep[r]);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, TW, TH);
        glGenFramebuffers(1, &fbo[r]);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[r]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, col[r], 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, dep[r]);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    make_idx(idx_big, BIG_Q);
    make_idx(idx_small, SMALL_Q);
}

static void attribs(const vtx *v)               /* client arrays, or offsets in the bound buffer (v NULL-based) */
{
    glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, sizeof(vtx), &v->x);
    glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vtx), &v->diffuse);
    glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vtx), &v->specular);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof(vtx), &v->u);
}

static void draw_client(const vtx *v, const uint16_t *idx, int ni)
{
    attribs(v);
    glDrawElements(GL_TRIANGLES, ni, GL_UNSIGNED_SHORT, idx);
}

/* draw from buffers vb, ib; reset: the attributes pointed back at client memory after (the plan),
 * else left on the buffer as static_vbo left them */
static void draw_vbo(GLuint vb, GLuint ib, int ni, int reset)
{
    glBindBuffer(GL_ARRAY_BUFFER, vb);
    attribs((const vtx *)0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    glDrawElements(GL_TRIANGLES, ni, GL_UNSIGNED_SHORT, NULL);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    if (reset) {
        static const vtx none;
        attribs(&none);
    }
}

static void upload(GLuint *vb, GLuint *ib, const vtx *v, int nv)
{
    glGenBuffers(1, vb);
    glBindBuffer(GL_ARRAY_BUFFER, *vb);
    glBufferData(GL_ARRAY_BUFFER, nv * (GLsizei)sizeof(vtx), v, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glGenBuffers(1, ib);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, *ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, NI(BIG_Q) * 2, idx_big, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

/* ---- part A: the modes ---------------------------------------------------------------------- */
enum { M_REF, M_CLIENT, M_NEW_DELETE, M_REDATA, M_CHURN, M_SAFE, M_DANGLE, M_N };
static const char *const MODE_NAME[M_N] = {
    "reference: client arrays, glFinish every frame",
    "control: client arrays, pipelined (checks the read-back)",
    "static_vbo as it was: a new buffer at each version, the old deleted at once, attributes left on it",
    "one buffer per mesh, glBufferData again at each version",
    "a new buffer every frame for every big mesh, deleted right after its draw",
    "the plan: a new buffer at each version, the old kept until the end (glFinish then deleted), attributes reset",
    "a dangling attribute: buffers deleted at once and a_spec left on the deleted buffer for the client draws",
};

static uint32_t ref_crc[FRAMES];
static vtx bigv[NBIG][NV(BIG_Q)], smallv[NV(SMALL_Q)];
static uint8_t pix[RW * RH * 4];

static uint32_t crc_region(void)
{
    glReadPixels(0, 0, RW, RH, GL_RGBA, GL_UNSIGNED_BYTE, pix);
    uint32_t h = 2166136261u;
    for (int i = 0; i < RW * RH * 4; i += 4) {
        uint32_t w;
        memcpy(&w, pix + i, 4);
        h = (h ^ w) * 16777619u;
    }
    return h;
}

static void run_mode(int mode)
{
    static GLuint vb[NBIG], ib[NBIG];
    static uint32_t ver[NBIG];
    static GLuint grave[8192];
    int ngrave = 0;
    memset(vb, 0, sizeof vb), memset(ib, 0, sizeof ib), memset(ver, 0xff, sizeof ver);
    unsigned differ = 0, first = 0, deleted = 0, made = 0;
    const uint64_t t0 = now_us();
    for (int k = 0; k < FRAMES + LAG; k++) {
        if (k >= LAG) {                             /* frame k - LAG, drawn three frames ago */
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[(k - LAG) % RING]);
            const uint32_t c = crc_region();
            if (mode == M_REF)
                ref_crc[k - LAG] = c;
            else if (c != ref_crc[k - LAG] && !differ++)
                first = (unsigned)(k - LAG);
        }
        if (k < FRAMES) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[k % RING]);
            glViewport(0, 0, TW, TH);
            glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            int s = 0;
            for (int m = 0; m < NBIG; m++) {
                const uint32_t v = version_of(m, k);
                if (mode == M_CHURN || v != ver[m]) {
                    make_mesh(bigv[m], BIG_Q, m, (uint32_t)m * 1000003u + v);
                    if (mode >= M_NEW_DELETE && vb[m] && mode != M_REDATA && mode != M_CHURN) {
                        if (mode == M_SAFE) {
                            if (ngrave + 2 <= (int)(sizeof grave / sizeof grave[0]))
                                grave[ngrave++] = vb[m], grave[ngrave++] = ib[m];
                        } else
                            glDeleteBuffers(1, &vb[m]), glDeleteBuffers(1, &ib[m]), deleted += 2;
                        vb[m] = ib[m] = 0;
                    }
                    if (mode == M_REDATA && vb[m]) {
                        glBindBuffer(GL_ARRAY_BUFFER, vb[m]);
                        glBufferData(GL_ARRAY_BUFFER, NV(BIG_Q) * (GLsizei)sizeof(vtx), bigv[m], GL_STATIC_DRAW);
                        glBindBuffer(GL_ARRAY_BUFFER, 0);
                    } else if (mode >= M_NEW_DELETE && (!vb[m] || mode == M_CHURN))
                        upload(&vb[m], &ib[m], bigv[m], NV(BIG_Q)), made += 2;
                    ver[m] = v;
                }
                if (mode <= M_CLIENT)
                    draw_client(bigv[m], idx_big, NI(BIG_Q));
                else
                    draw_vbo(vb[m], ib[m], NI(BIG_Q), mode == M_SAFE);
                if (mode == M_CHURN)
                    glDeleteBuffers(1, &vb[m]), glDeleteBuffers(1, &ib[m]), vb[m] = ib[m] = 0, deleted += 2;
                for (int r = 0; r < 2 && s < NSMALL; r++, s++) {   /* the small ones between, as client arrays */
                    make_mesh(smallv, SMALL_Q, 8 * 4 + s, (uint32_t)s * 31u + (uint32_t)k);
                    if (mode == M_DANGLE) {                         /* a_spec not set again: left on the deleted buffer */
                        glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, sizeof(vtx), &smallv->x);
                        glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vtx), &smallv->diffuse);
                        glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof(vtx), &smallv->u);
                        glDrawElements(GL_TRIANGLES, NI(SMALL_Q), GL_UNSIGNED_SHORT, idx_small);
                    } else
                        draw_client(smallv, idx_small, NI(SMALL_Q));
                }
            }
            if (mode == M_REF)
                glFinish();
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);       /* the display: cleared, swapped (vitaGL's frame count) */
        glClear(GL_COLOR_BUFFER_BIT);
        vglSwapBuffers(GL_FALSE);
    }
    glFinish();
    for (int m = 0; m < NBIG; m++)
        if (vb[m])
            glDeleteBuffers(1, &vb[m]), glDeleteBuffers(1, &ib[m]);
    if (ngrave)
        glDeleteBuffers(ngrave, grave);
    const double ms = (double)(now_us() - t0) / 1000.0 / (FRAMES + LAG);
    if (mode == M_REF)
        LOG("A%d %s: %d frames, %.2f ms a frame\n", mode, MODE_NAME[mode], FRAMES, ms);
    else
        LOG("A%d %s: %u of %d frames differ from the reference%s%u; buffers made %u, deleted %u; %.2f ms a frame\n", mode,
            MODE_NAME[mode], differ, FRAMES, differ ? ", the first at frame " : "", differ ? first : 0u, made, deleted, ms);
}

/* ---- part B: what a draw costs this thread ------------------------------------------------- */
static void cost(int q, int ndraws)
{
    const int nv = NV(q), ni = NI(q);
    vtx *v = malloc((size_t)nv * sizeof *v);
    uint16_t *x = malloc((size_t)ni * 2);
    if (!v || !x) {
        LOG("# B: no memory for %d vertices\n", nv);
        return;
    }
    make_mesh(v, q, 0, 12345u);
    make_idx(x, q);
    GLuint vb, ib;
    glGenBuffers(1, &vb);
    glBindBuffer(GL_ARRAY_BUFFER, vb);
    glBufferData(GL_ARRAY_BUFFER, nv * (GLsizei)sizeof(vtx), v, GL_STATIC_DRAW);
    glGenBuffers(1, &ib);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * 2, x, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0), glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int way = 0; way < 2; way++) {
        uint64_t cpu = 0, gpu = 0;
        const int frames = 30;
        for (int f = 0; f < frames + 2; f++) {      /* the first two not counted (shader patching, caches) */
            glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
            glViewport(0, 0, TW, TH);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            const uint64_t a = now_us();
            for (int d = 0; d < ndraws; d++)
                if (way)
                    draw_vbo(vb, ib, ni, 1);
                else
                    draw_client(v, x, ni);
            const uint64_t b = now_us();
            glFinish();
            const uint64_t c = now_us();
            if (f >= 2)
                cpu += b - a, gpu += c - b;
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            vglSwapBuffers(GL_FALSE);
        }
        LOG("B %s, %d vertices (%d KB) and %d indices a draw, %d draws a frame: %.2f us a draw on this thread, "
            "%.2f ms a frame of draws then %.2f ms of glFinish\n",
            way ? "GPU buffers" : "client arrays", nv, nv * 32 / 1024, ni, ndraws,
            (double)cpu / frames / ndraws, (double)cpu / frames / 1000.0, (double)gpu / frames / 1000.0);
    }
    glDeleteBuffers(1, &vb), glDeleteBuffers(1, &ib);
    free(v), free(x);
}


/* ---- part C (run 2): static_vbo with what the port had and run 1 did not ------------------- */
/* Run 1 found every lifetime pattern right (performance-facts.md §1b). The port of 2026-11-15 also
 * had: 36-byte vertices with a fog attribute, lit draws of 48 bytes with their normals (a sixth
 * attribute turned on and off around each, a program of their own: the stride changing from draw to
 * draw, which vitaGL's vertex layout cache follows), textures (one uploaded again now and then),
 * VRAM in use, and a heavier frame with a large merged client run. Each variant adds them, one at a
 * time then together; each is drawn three ways: its own reference (client arrays, glFinish every
 * frame), static_vbo as it was, and the plan. */
enum { A_FOG = 4, A_NRM = 5 };
typedef struct { int fog, lit, tex, vram, heavy; const char *name; } variant;
static const variant VAR[] = {
    { 0, 0, 0, 0, 0, "base: run 1's scene (32-byte vertices)" },
    { 1, 0, 0, 0, 0, "36-byte vertices with the fog attribute (the port's hal_vertex then)" },
    { 1, 1, 0, 0, 0, "fog + lit draws (48 bytes with normals, a sixth attribute on and off, a second program)" },
    { 1, 0, 1, 0, 0, "fog + textures (four, one uploaded again every 50 frames)" },
    { 1, 1, 1, 0, 0, "fog + lit + textures" },
    { 1, 1, 1, 1, 0, "fog + lit + textures, VRAM nearly full" },
    { 1, 1, 1, 0, 1, "fog + lit + textures, a heavy frame: 96 big meshes and a merged client run of ~20 000 vertices" },
};
enum { W_REF, W_WAS, W_PLAN, W_N };
static const char *const WAY_NAME[W_N] = { "reference", "static_vbo as it was", "the plan" };
static GLuint progs[2][2][2];                  /* [fog][lit][tex] */
static GLuint tex4[4];
enum { HQ = 140 };                              /* the heavy frame's merged run: 141 x 141 vertices */
static uint8_t cbig[96][NV(BIG_Q) * 48], csmall[NV(SMALL_Q) * 48];
static uint8_t *cheavy;
static uint16_t *iheavy;

static GLuint prog_for(int fog, int lit, int tex)
{
    char vs[1024], fs[512];
    snprintf(vs, sizeof vs,
             "attribute vec4 a_pos; attribute vec4 a_diff; attribute vec4 a_spec; attribute vec2 a_uv;%s%s\n"
             "varying vec4 v_c; varying vec2 v_uv;\n"
             "void main() { gl_Position = a_pos; v_c = a_diff.bgra * 0.75 + a_spec.bgra;%s%s v_uv = a_uv; }\n",
             fog ? " attribute float a_fog;" : "", lit ? " attribute vec3 a_nrm;" : "", fog ? " v_c.b += a_fog * 0.05;" : "",
             lit ? " v_c.rgb += a_nrm * 0.1;" : "");
    snprintf(fs, sizeof fs, "varying vec4 v_c; varying vec2 v_uv;%s\nvoid main() { gl_FragColor = v_c%s; }\n",
             tex ? " uniform sampler2D u_tex;" : "", tex ? " * texture2D(u_tex, v_uv)" : "");
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(p, A_POS, "a_pos");
    glBindAttribLocation(p, A_DIFF, "a_diff");
    glBindAttribLocation(p, A_SPEC, "a_spec");
    glBindAttribLocation(p, A_UV, "a_uv");
    if (fog)
        glBindAttribLocation(p, A_FOG, "a_fog");
    if (lit)
        glBindAttribLocation(p, A_NRM, "a_nrm");
    glLinkProgram(p);
    if (tex) {
        glUseProgram(p);
        glUniform1i(glGetUniformLocation(p, "u_tex"), 0);
    }
    return p;
}

/* a mesh in the variant's format: the 32-byte fields, then fog (4) and the normal (12) when asked */
static int stride_of(int fog, int lit) { return 32 + (fog ? 4 : 0) + (lit ? 12 : 0); }
static void make_fmt(uint8_t *out, int q, int tile, uint32_t seed, int fog, int lit)
{
    static vtx tmp[NV(HQ)];
    make_mesh(tmp, q, tile, seed);
    const int st = stride_of(fog, lit), nv = NV(q);
    for (int k = 0; k < nv; k++) {
        uint8_t *o = out + (size_t)k * st;
        memcpy(o, &tmp[k], 32);
        if (fog) {
            const float f = (float)(hash32(seed + (uint32_t)k) & 1023) / 1023.0f;
            memcpy(o + 32, &f, 4);
        }
        if (lit) {
            const uint32_t h = hash32(seed ^ (uint32_t)k * 2654435761u);
            const float n[3] = { (float)(h & 255) / 255.0f, (float)(h >> 8 & 255) / 255.0f, (float)(h >> 16 & 255) / 255.0f };
            memcpy(o + 32 + (fog ? 4 : 0), n, 12);
        }
    }
}

static void attribs_fmt(const uint8_t *base, int fog, int lit)
{
    const int st = stride_of(fog, lit);
    glVertexAttribPointer(A_POS, 4, GL_FLOAT, GL_FALSE, st, base);
    glVertexAttribPointer(A_DIFF, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, base + 16);
    glVertexAttribPointer(A_SPEC, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, base + 20);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, st, base + 24);
    if (fog)
        glVertexAttribPointer(A_FOG, 1, GL_FLOAT, GL_FALSE, st, base + 32);
    if (lit)
        glVertexAttribPointer(A_NRM, 3, GL_FLOAT, GL_FALSE, st, base + 32 + (fog ? 4 : 0));
}

static void tex_upload(int t, uint32_t seed, int first)
{
    static uint32_t px[64 * 64];
    for (int i = 0; i < 64 * 64; i++)
        px[i] = 0xff000000u | (hash32(seed * 4099u + (uint32_t)i) & 0xffffffu) | 0x00808080u;
    glBindTexture(GL_TEXTURE_2D, tex4[t]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, first ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR);
    if (first)
        glGenerateMipmap(GL_TEXTURE_2D);       /* the port: mipmaps at a texture's first upload only */
}

static uint32_t refc[FRAMES];

static void run_variant(const variant *V, int way)
{
    const int nbig = V->heavy ? 96 : NBIG;
    static GLuint vb[96], ib[96], grave[16384];
    static uint32_t ver[96];
    int ngrave = 0;
    memset(vb, 0, sizeof vb), memset(ib, 0, sizeof ib), memset(ver, 0xff, sizeof ver);
    unsigned differ = 0, first = 0, made = 0, deleted = 0;
    if (V->tex)
        for (int t = 0; t < 4; t++)
            tex_upload(t, (uint32_t)t, 1);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (V->fog)
        glEnableVertexAttribArray(A_FOG);       /* the port: every attribute up to fog enabled once */
    else
        glDisableVertexAttribArray(A_FOG);
    glDisableVertexAttribArray(A_NRM);
    const uint64_t t0 = now_us();
    for (int k = 0; k < FRAMES + LAG; k++) {
        if (k >= LAG) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[(k - LAG) % RING]);
            const uint32_t c = crc_region();
            if (way == W_REF)
                refc[k - LAG] = c;
            else if (c != refc[k - LAG] && !differ++)
                first = (unsigned)(k - LAG);
        }
        if (k < FRAMES) {
            if (V->tex && k && !(k % 50))       /* a texture written again (the same id) */
                tex_upload(k / 50 % 4, (uint32_t)(k / 50) + 100u, 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[k % RING]);
            glViewport(0, 0, TW, TH);
            glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            int s = 0;
            for (int m = 0; m < nbig; m++) {
                const int lit = V->lit && (m & 1), tx = V->tex && (m % 3 != 0);
                const int st = stride_of(V->fog, lit);
                const uint32_t v = version_of(m, k);
                if (v != ver[m]) {
                    make_fmt(cbig[m], BIG_Q, m % 64, (uint32_t)m * 1000003u + v, V->fog, lit);
                    if (way != W_REF) {
                        if (vb[m]) {
                            if (way == W_PLAN && ngrave + 2 <= (int)(sizeof grave / sizeof grave[0]))
                                grave[ngrave++] = vb[m], grave[ngrave++] = ib[m];
                            else
                                glDeleteBuffers(1, &vb[m]), glDeleteBuffers(1, &ib[m]), deleted += 2;
                        }
                        glGenBuffers(1, &vb[m]);
                        glBindBuffer(GL_ARRAY_BUFFER, vb[m]);
                        glBufferData(GL_ARRAY_BUFFER, NV(BIG_Q) * st, cbig[m], GL_STATIC_DRAW);
                        glBindBuffer(GL_ARRAY_BUFFER, 0);
                        glGenBuffers(1, &ib[m]);
                        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib[m]);
                        glBufferData(GL_ELEMENT_ARRAY_BUFFER, NI(BIG_Q) * 2, idx_big, GL_STATIC_DRAW);
                        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                        made += 2;
                    }
                    ver[m] = v;
                }
                glUseProgram(progs[V->fog][lit][tx]);
                glBindTexture(GL_TEXTURE_2D, tx ? tex4[m % 4] : 0);
                if (lit)
                    glEnableVertexAttribArray(A_NRM);
                if (way == W_REF) {
                    attribs_fmt(cbig[m], V->fog, lit);
                    glDrawElements(GL_TRIANGLES, NI(BIG_Q), GL_UNSIGNED_SHORT, idx_big);
                } else {
                    glBindBuffer(GL_ARRAY_BUFFER, vb[m]);
                    attribs_fmt((const uint8_t *)0, V->fog, lit);
                    glBindBuffer(GL_ARRAY_BUFFER, 0);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib[m]);
                    glDrawElements(GL_TRIANGLES, NI(BIG_Q), GL_UNSIGNED_SHORT, NULL);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                    if (way == W_PLAN) {
                        static const uint8_t none[48];
                        attribs_fmt(none, V->fog, lit);
                    }
                }
                if (lit)
                    glDisableVertexAttribArray(A_NRM);
                for (int r = 0; r < 2 && s < NSMALL; r++, s++) {    /* small ones between: client arrays, unlit */
                    make_fmt(csmall, SMALL_Q, 32 + s % 32, (uint32_t)s * 31u + (uint32_t)k, V->fog, 0);
                    glUseProgram(progs[V->fog][0][0]);
                    glBindTexture(GL_TEXTURE_2D, 0);
                    attribs_fmt(csmall, V->fog, 0);
                    glDrawElements(GL_TRIANGLES, NI(SMALL_Q), GL_UNSIGNED_SHORT, idx_small);
                }
                if (V->heavy && m == nbig / 2) {    /* the merged run, as client arrays */
                    make_fmt(cheavy, HQ, 0, (uint32_t)k * 77u, V->fog, 0);
                    glUseProgram(progs[V->fog][0][0]);
                    attribs_fmt(cheavy, V->fog, 0);
                    glDrawElements(GL_TRIANGLES, NI(HQ), GL_UNSIGNED_SHORT, iheavy);
                }
            }
            if (way == W_REF)
                glFinish();
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        vglSwapBuffers(GL_FALSE);
    }
    glFinish();
    for (int m = 0; m < nbig; m++)
        if (vb[m])
            glDeleteBuffers(1, &vb[m]), glDeleteBuffers(1, &ib[m]);
    if (ngrave)
        glDeleteBuffers(ngrave, grave);
    const double ms = (double)(now_us() - t0) / 1000.0 / (FRAMES + LAG);
    if (way == W_REF)
        LOG("C %s | %s: %.2f ms a frame\n", V->name, WAY_NAME[way], ms);
    else
        LOG("C %s | %s: %u of %d frames differ%s%u; buffers made %u, deleted %u; %.2f ms a frame\n", V->name, WAY_NAME[way], differ,
            FRAMES, differ ? ", the first at frame " : "", differ ? first : 0u, made, deleted, ms);
}

static void part_c(void)
{
    for (int f = 0; f < 2; f++)
        for (int l = 0; l < 2; l++)
            for (int t = 0; t < 2; t++)
                progs[f][l][t] = prog_for(f, l, t);
    glGenTextures(4, tex4);
    cheavy = malloc((size_t)NV(HQ) * 48);
    iheavy = malloc((size_t)NI(HQ) * 2);
    if (!cheavy || !iheavy) {
        LOG("# C: no memory\n");
        return;
    }
    make_idx(iheavy, HQ);
    for (unsigned v = 0; v < sizeof VAR / sizeof VAR[0]; v++) {
        GLuint fill[64];
        int nfill = 0;
        if (VAR[v].vram) {                      /* 4 MB textures until less than 6 MB of VRAM is free */
            static uint8_t zero[1024 * 1024 * 4];
            while (nfill < 64 && vglMemFree(VGL_MEM_VRAM) > 10u * 1024 * 1024) {
                glGenTextures(1, &fill[nfill]);
                glBindTexture(GL_TEXTURE_2D, fill[nfill]);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1024, 1024, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero);
                nfill++;
            }
            glBindTexture(GL_TEXTURE_2D, 0);
            LOG("# C VRAM filled: %d textures of 4 MB, %.1f MB of VRAM free\n", nfill, vglMemFree(VGL_MEM_VRAM) / 1048576.0);
        }
        for (int way = 0; way < W_N; way++) {
            LOG("# C%u %s starting\n", v, WAY_NAME[way]);
            run_variant(&VAR[v], way);
        }
        if (nfill)
            glFinish(), glDeleteTextures(nfill, fill);
    }
    glUseProgram(prog);
}

/* the drawing on a thread of its own on core 1, vitaGL made on the main thread: as the port
 * (hal_init on the game's thread, every GL call on the render thread) */
static void *draw_thread(void *arg)
{
    (void)arg;
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1);
    if (RUN_B)
        for (int q = 8; q <= 64; q *= 2)
            cost(q, q <= 16 ? 200 : 40);
    if (RUN_A)
        for (int mode = 0; mode < M_N; mode++) {
            LOG("# A%d starting\n", mode);
            run_mode(mode);
        }
    part_c();
    return NULL;
}

int main(void)
{
    sceIoMkdir("ux0:data/sr2", 0777);
    out = fopen("ux0:data/sr2/gpubench.txt", "w");
    if (!out)
        sceKernelExitProcess(1);
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_0);   /* the port's game thread's core */
    LOG("# vita_gpubench (study/vita_gpubench), clocks MHz: arm %d bus %d gpu %d; the port's vitaGL settings\n",
        scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());
    gl_setup();
    LOG("# vitaGL %s; %d frames a mode, read back %d frames late from a ring of %d targets\n", (const char *)glGetString(GL_VERSION),
        FRAMES, LAG, RING);
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1u << 20);  /* the port's render thread's stack */
    if (pthread_create(&t, &at, draw_thread, NULL))
        LOG("# no drawing thread\n");
    else
        pthread_join(t, NULL);
    LOG("# done\n");
    fclose(out);
    sceKernelExitProcess(0);
    return 0;
}
