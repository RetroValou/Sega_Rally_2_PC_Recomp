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
 * The port's settings (platform/vita/hal_vita.c hal_init, main.c): the same vitaGL (extern/vitagl,
 * the release profile), the same pool sizes, garbage collector on core 2, 2 display buffers, no
 * MSAA, a 960x544 RGBA target with a 16-bit depth buffer drawn through a framebuffer object, the
 * clocks 444/222/222/166 MHz, the drawing thread on core 1, vsync off (the measuring builds').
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
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1);   /* the port's render thread's core */
    LOG("# vita_gpubench (study/vita_gpubench), clocks MHz: arm %d bus %d gpu %d; the port's vitaGL settings\n",
        scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());
    gl_setup();
    LOG("# vitaGL %s; %d frames a mode, read back %d frames late from a ring of %d targets\n", (const char *)glGetString(GL_VERSION),
        FRAMES, LAG, RING);
    for (int q = 8; q <= 64; q *= 2)                 /* 81 .. 4225 vertices: the scenery's sizes */
        cost(q, q <= 16 ? 200 : 40);
    for (int mode = 0; mode < M_N; mode++) {
        LOG("# A%d starting\n", mode);
        run_mode(mode);
    }
    LOG("# done\n");
    fclose(out);
    sceKernelExitProcess(0);
    return 0;
}
