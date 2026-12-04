/* gfx_gl.h — the OpenGL renderer's own calls (gfx_gl.c), made by
 * gfx_thread.c only: on the calling thread, or on the render thread that
 * owns the GL context. src/ sees src/hal/hal.h's hal_gfx_* instead. */
#ifndef SR2_GFX_GL_H
#define SR2_GFX_GL_H
#include <stdint.h>
#include "hal.h"

#define GFXGL_MAX_TEX 4096              /* texture ids 1..GFXGL_MAX_TEX-1 */

int gfxgl_ready(void);
int gfxgl_direct(void);
void gfxgl_target(uint32_t w, uint32_t h);
void gfxgl_texture(int id, int w, int h, const uint8_t *rgba);
void gfxgl_texture_free(int id);
void gfxgl_clear(int x1, int y1, int x2, int y2, int flags, uint32_t argb, float z);
hal_vertex *gfxgl_vertex_space(int nv);
int gfxgl_draw_static(const hal_draw_state *s, int prim, int id, uint32_t ver, const hal_vertex *v, int nv,
                      const uint16_t *idx, int ni);
void gfxgl_static_free(int id);
void gfxgl_static_reset(void);
void gfxgl_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
void gfxgl_read(uint8_t *rgba);
void gfxgl_write(const uint8_t *rgba);
void gfxgl_present(void);
void gfxgl_prewarm(void);
/* at a first start (gl_host_shaders_marker missing, or written for other
 * shaders' text): every known drawing program made now, progress(done, total)
 * after each (a screen of the platform's), then the marker written; 1 when it
 * ran. Later, a program the platform's shader cache had lost (made slowly)
 * removes the marker, so that the next start makes them all again. */
int gfxgl_compile_all(void (*progress)(int done, int total));

/* The split of core 1's draws: exclusive time by part, kept by a stack of nested regions (gfx_thread.c).
 * Each region costs two clock reads, counted in sr2_gfx_ds_n. In the draw bench (SR2_DRAWBENCH,
 * c1split=2, study/vita_drawbench) and in the diagnostics bench builds (SR2_PROF and SR2_WORK:
 * options.txt `c1split=N` times one list in N, bench.csv's r_ds_* columns; 2026-12-04). */
#if defined(SR2_DRAWBENCH) || (defined(SR2_PROF) && defined(SR2_WORK))
#define SR2_C1SPLIT 1
#endif
enum { SR2_DS_OUR,      /* src/dx6's draw_exec less what it hands the backend: freeze, conversion, state */
       SR2_DS_BATCH,    /* the backend's batching: gfxgl_draw(_static), flush_held (held copies, sort, merge) */
       SR2_DS_STATE,    /* draw_now less its draw call: vitaGL's state, uniforms and attribute calls */
       SR2_DS_CALL_CL,  /* the draw call from client arrays (vitaGL copies the vertices inside it) */
       SR2_DS_CALL_VB,  /* the draw call from GPU buffers (static_vbo, the course's arena) */
       SR2_DS_UPLOAD,   /* a frozen mesh's buffers made (gfxgl_draw_static's upload) */
       SR2_DS_SWAP,     /* the present's swap (vitaGL's vglSwapBuffers: ends the scene, may wait for the GPU) */
       SR2_DS_JOB,      /* a render-thread job (OP_JOB: the course's nodes, the lighting...) less its draws */
       /* inside src/dx6's draw_exec (d3d.c DS_GEN.., the same numbers; 2026-12-04) */
       SR2_DS_GEN,      /* d3d_draw_gen's vertices made (sprites, grid, quads) */
       SR2_DS_FADE,     /* a handed-over fade made in the draw's copy (fd_apply) */
       SR2_DS_FZ,       /* fz_raw: the frozen copy checked against the game's bytes, found or stored */
       SR2_DS_LIGHT,    /* the deferred lighting on the CPU (the draws the GPU does not light) */
       SR2_DS_PROD,     /* r_products: the matrices' products */
       SR2_DS_SETUP,    /* the kept conversion looked up, the draw's state and shader made */
       SR2_DS_CONV,     /* the vertices converted for the platform (copy_all, the per-vertex loop) */
       SR2_DS_N };
#ifdef SR2_C1SPLIT
extern volatile uint64_t sr2_gfx_ds_ns[SR2_DS_N], sr2_gfx_ds_n[SR2_DS_N], sr2_gfx_ds_v[SR2_DS_N];
int sr2_ds_push(int part);      /* 1 when the region is timed (pass its result to sr2_ds_pop) */
void sr2_ds_pop(int pushed);
#define SR2_DS_WRAP(part, call)                 \
    do {                                        \
        const int ds_ok_ = sr2_ds_push(part);   \
        call;                                   \
        sr2_ds_pop(ds_ok_);                     \
    } while (0)
#else
#define SR2_DS_WRAP(part, call) call
#endif

#endif
