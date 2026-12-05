/* prof.h — the performance probe (PS Vita first). Compiled out unless built
 * with -DSR2_PROF (platform/vita: `make PROF=1`): every macro below is then
 * empty and PROF_ABL() is the constant 0, so the default build is the one
 * without a probe. src/ makes no platform call: the clock and the report
 * live in platform/common/prof.c.
 *
 * What it measures (README of platform/vita, "Profiling"):
 * - the frame period, present to present, with min / avg / p50 / p95 / p99 / max;
 * - where the CPU's wall time goes, per frame, in buckets (PROF_B_*), kept
 *   apart per core: the game's thread (core 0: the rest of its frame is
 *   "guest", the lifted game and win32hle) and the others (core 1, the
 *   render thread: its busy time and what it spent it on);
 * - what the scene asks of the GPU: draws, vertices, triangles, and the
 *   screen area submitted (in screens of 640x480: the overdraw), split by
 *   state (blended, colour-keyed, fogged, textured, no depth test);
 * - the ablations (PROF_ABL_*): the same scene with one cost removed, live
 *   (SELECT + d-pad on the console, or prof.cfg), to find what the GPU pays for.
 * The GPU's own time cannot be read from here without stalling it: the CPU's
 * wait in the swap and in the readbacks is what shows a GPU-bound frame. */
#ifndef SR2_PROF_H
#define SR2_PROF_H

enum {                                  /* where the CPU's time goes */
    PROF_B_XFORM,                       /* d3d_draw: vertices to clip space (CPU) */
    PROF_B_DRAW,                        /* hal_gfx_draw: GL state and submission */
    PROF_B_CLEAR,                       /* hal_gfx_clear */
    PROF_B_CONV,                        /* CPU pixel conversions: textures, Lock, Unlock */
    PROF_B_TEXUP,                       /* hal_gfx_texture: the GL upload */
    PROF_B_READ,                        /* hal_gfx_read: glReadPixels (waits for the GPU) */
    PROF_B_WRITE,                       /* hal_gfx_write: upload + full-screen draw */
    PROF_B_FINISH,                      /* glFinish before the swap (sync=1 only) */
    PROF_B_BLIT,                        /* hal_gfx_present up to the swap: 640x480 -> screen */
    PROF_B_SWAP,                        /* the swap: waits for a free buffer (GPU-bound) */
    PROF_B_SLEEP,                       /* the game's thread asleep: sched_yield, usleep (win32hle's waits, Sleep) */
    PROF_B_LOCK,                        /* the game's thread waiting for a mutex (win32hle's machine lock) */
    PROF_B_LIGHT,                       /* deferred lighting (d3d_defer_light), where the draws run */
    PROF_B_WAIT,                        /* the game's thread waiting for the render thread */
    PROF_B_BUSY,                        /* the render thread carrying out a frame's list (the others inside it) */
    PROF_B_REC,                         /* d3d_draw on the game's thread: the draw's state recorded (not draw_state) */
    PROF_B_VCOPY,                       /* d3d_draw: the vertices and indices copied into the job */
    PROF_B_LCMP,                        /* d3d_draw: a deferred-lit draw's vertices compared with their source */
    PROF_B_AUX,                         /* core 2: the auxiliary worker's jobs (hal_aux_post: vis_defer) */
    PROF_B_MIX,                         /* core 2: the sound's mixing (the platform's audio thread) */
    /* inside core 1's busy time, what xform and draw leave out (2026-11-12; the
     * per-draw ones sampled, PROF_SBEGIN: one draw in PROF_SAMPLE timed, scaled) */
    PROF_B_GEN,                         /* d3d_draw_gen's vertices made (sprites, grid, quads), per draw */
    PROF_B_FADE,                        /* a handed-over fade made in the draw's copy (fd_apply), per draw */
    PROF_B_FZ,                          /* the frozen scenery's copy found or stored (fz_raw), per draw */
    PROF_B_PROD,                        /* the matrices' products (r_products), per draw */
    PROF_B_FLUSH,                       /* the held run drawn from a clear, a texture, a target, a read or the present */
    PROF_B_TEXGL,                       /* a texture's GL upload and its mipmaps, where the picture calls run */
    PROF_B_COUNT
};

enum {                                  /* ablations: one cost removed */
    PROF_ABL_NODRAW     = 1 << 0,       /* no hal_gfx_draw: no GPU work from the scene */
    PROF_ABL_TINY       = 1 << 1,       /* scissor 1x1: vertices and set-up, no fragments */
    PROF_ABL_NOTEX      = 1 << 2,       /* no texture fetch */
    PROF_ABL_NOBLEND    = 1 << 3,       /* blending off */
    PROF_ABL_NOFOG      = 1 << 4,       /* fog off */
    PROF_ABL_NODISCARD  = 1 << 5,       /* the shader without its colour-key discard */
    PROF_ABL_NEAREST    = 1 << 6,       /* nearest filtering */
    PROF_ABL_NOREADBACK = 1 << 7,       /* no Lock readback, no Unlock write-back */
    PROF_ABL_NOBLIT     = 1 << 8,       /* no 640x480 -> screen pass (the swap stays) */
    PROF_ABL_COUNT      = 9
};

#ifdef SR2_PROF
#include <stdint.h>
#include "hal.h"

extern unsigned sr2_prof_ablate_mask;   /* PROF_ABL_* bits in force */
uint64_t sr2_prof_now(void);            /* microseconds, monotonic */
void sr2_prof_add(int bucket, uint64_t t0);                 /* += now - t0 */
void sr2_prof_init(void);               /* reads prof.cfg (the game folder, the cwd); before hal_init */
void sr2_prof_frame(void);              /* a frame was presented */
void sr2_prof_mark(void);               /* report now and start a new window */
void sr2_prof_step(void);               /* the frame gate ran a simulation step (harness.c: entry probe of 0x470fd0) */
void sr2_prof_next_mode(int step);      /* the next / previous ablation (0: none) */
void sr2_prof_draw(const hal_draw_state *s, int prim, const hal_vertex *v, int nv, const uint16_t *idx, int ni);
void sr2_prof_texture(int w, int h);    /* a texture uploaded */
int sr2_prof_cfg_int(const char *key, int dflt);
int sr2_prof_main_thread(void);         /* the caller is the thread that ran sr2_prof_init (the game's) */
void sr2_prof_core2(void);              /* the calling thread's buckets are core 2's (the worker, the sound) */
void sr2_prof_wrote(void);              /* a diagnostic wrote to the log or the card in this frame */
/* how many times (platform/common/prof.c): the hot probe and the bench mark the
 * frames a diagnostic's own writing slowed (the [prof] report made
 * most of the slow frames of runs 27 and 28) */
extern volatile uint32_t sr2_prof_writes;

#define PROF_BEGIN(t)       uint64_t t = sr2_prof_now()
#define PROF_END(b, t)      sr2_prof_add((b), (t))
/* sampled: the clock is a system call on the console (~1.2 us a read), too dear for
 * several laps a draw; `on` is true one call in PROF_SAMPLE, the time scaled by it */
#define PROF_SAMPLE         4u
void sr2_prof_add_scaled(int bucket, uint64_t t0, uint32_t scale);
#define PROF_SBEGIN(t, on)  uint64_t t = (on) ? sr2_prof_now() : 0
#define PROF_SEND(b, t, on) do { if (on) sr2_prof_add_scaled((b), (t), PROF_SAMPLE); } while (0)
#define PROF_ABL(bit)       ((sr2_prof_ablate_mask & (unsigned)(bit)) != 0)
#define PROF_FRAME()        sr2_prof_frame()
#define PROF_DRAW(s, prim, v, nv, idx, ni)  sr2_prof_draw((s), (prim), (v), (nv), (idx), (ni))
#define PROF_TEXTURE(w, h)  sr2_prof_texture((w), (h))
#define PROF_WROTE()        sr2_prof_wrote()
#define PROF_CORE2()        sr2_prof_core2()
#else
#define PROF_BEGIN(t)       ((void)0)
#define PROF_END(b, t)      ((void)0)
#define PROF_SBEGIN(t, on)  ((void)0)
#define PROF_SEND(b, t, on) ((void)0)
#define PROF_ABL(bit)       0
#define PROF_CORE2()        ((void)0)
#define PROF_FRAME()        ((void)0)
#define PROF_DRAW(s, prim, v, nv, idx, ni)  ((void)0)
#define PROF_TEXTURE(w, h)  ((void)0)
#define PROF_WROTE()        ((void)0)
#endif

#endif
