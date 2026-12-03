/* d3d/drawcap.h — the draw capture's hooks (SR2_DRAWCAP) and the jobs' fingerprints (SR2_DRAWCAP,
 * SR2_DRAWBENCH): what src/dx6 is asked by the game, recorded on the PC, replayed on the PS Vita by
 * study/vita_drawbench (d3d/drawcap.c, docs: study/vita_drawbench/README.md). Study builds only:
 * an ordinary build sees none of it.
 * Part of d3d.c, included near its top (before the first job): never compiled alone. */

/* every op of the capture's file (drawcap.c writes and reads them) */
enum {
    DC_STATE = 1, DC_MEM = 2, DC_FRAME = 3, DC_TEXLIST = 4, DC_END = 5,
    DC_RS = 10, DC_XFORM, DC_MULXFORM, DC_VIEWPORT, DC_RESIZED, DC_MATERIAL, DC_MAT_HANDLE, DC_LIGHT, DC_VP_LIGHT,
    DC_LIGHT_STATE, DC_TEXTURE, DC_TEX_HANDLE, DC_DRAW, DC_DRAW_GEN, DC_CLEAR, DC_SURF_LOCKED, DC_SURF_WRITTEN,
    DC_SURF_GONE, DC_NATIVE_BG, DC_STATIC_HINT, DC_DEFER_LIGHT, DC_FADE_DEFER, DC_FADE_FLUSH, DC_FADE_FLUSH_WHY,
    DC_FADE_HINT, DC_VERTS_WRITTEN, DC_VERTS_MOBILE, DC_SKY_LAYER, DC_PRESENT, DC_MEM_FREED, DC_KEPT_SEND, DC_COURSE_BEGIN, DC_COURSE_ADD, DC_COURSE_END, DC_OPS
};

/* the jobs src/dx6 puts in the command list, seen on their way (their fingerprint, the last
 * draw's verdict): the real calls in brackets, which the macros below do not expand */
static void dcap_job_note(void (*fn)(const void *), const uint8_t *data, size_t size);
static void (*dcap_jfn)(const void *);
static uint8_t *dcap_jp;
static size_t dcap_jn;
static inline void *dcap_job_space(void (*fn)(const void *), size_t size)
{
    void *p = (hal_gfx_job_space)(fn, size);
    dcap_jfn = fn, dcap_jp = (uint8_t *)p, dcap_jn = size;
    return p;
}
static inline void dcap_job_done(void)
{
    if (dcap_jfn) {
        void (*f)(const void *) = dcap_jfn;
        dcap_jfn = NULL;
        dcap_job_note(f, dcap_jp, dcap_jn);
    }
    (hal_gfx_job_done)();
}
static inline void dcap_job(void (*fn)(const void *), const void *d, size_t n)
{
    dcap_job_note(fn, (const uint8_t *)d, n);
    (hal_gfx_job)(fn, d, n);
}
#define hal_gfx_job_space(fn, n) dcap_job_space((fn), (n))
#define hal_gfx_job_done() dcap_job_done()
#define hal_gfx_job(fn, d, n) dcap_job((fn), (d), (n))

#ifdef SR2_DRAWCAP
/* An entry of src/dx6 the game calls: recorded when the capture runs, on the game's thread, and
 * not from inside another entry (d3d_draw's own fade flushes are its, not the game's).
 * DCAP_HOLD() marks the entry; DCAP_NOW(op, blob, bytes, nargs, args...) records it (once). */
static int dcap_enter(void);
static void dcap_leave(int *v);
static void dcap_call(int v, int op, const void *blob, uint32_t blob_n, int n, ...);
#define DCAP_HOLD() int dcap_v_ __attribute__((cleanup(dcap_leave))) = dcap_enter()
#define DCAP_NOW(op, blob, blob_n, n, ...) dcap_call(dcap_v_, (op), (blob), (blob_n), (n), ##__VA_ARGS__)
#define DCAP(op, blob, blob_n, n, ...) DCAP_HOLD(); DCAP_NOW(op, blob, blob_n, n, ##__VA_ARGS__)
#define DCAP_F(f) dcap_fbits(f)
static void dcap_present_end(void);
static void dcap_defer_light(int v, uint32_t lo, uint32_t hi, uint32_t src, const void *fn, const void *to_gpu, int arg,
                             uint32_t n, int direct, const void *snap);
static void dcap_draw_gen(int v, uint32_t prim, uint32_t fvf, uint32_t nv, uint32_t ni, int indexed, d3d_vgen gen,
                          const void *payload, uint32_t bytes);
static inline uint32_t dcap_fbits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}
#endif
