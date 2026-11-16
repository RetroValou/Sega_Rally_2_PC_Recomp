/* gfx_native.h — graphics drawn natively instead of by the target's code
 * (rules.md « Graphics that give up authenticity », docs/design.md D14), in
 * the fast-inaccuracy builds only (never in check builds, SR2_GAME_HLE_CHECK).
 * Each can be switched off at run time (hal_option: the Vita's options.txt,
 * Linux's SR2_OPT_<NAME>=0), which runs the target's code instead.
 *
 * - native_bg: sr2-patcher's bgrow (the exe's 0x63b030, Title.dll's
 *   0x10131000, at each row of a .bg picture's copy into the locked back
 *   buffer) skipped; src/dx6 draws the picture as one textured quad at the
 *   next Unlock of the target, at any picture size.
 * - defer_light: MGameGL's vertex loop 0x1000cce0 copies the source vertices
 *   unlit and hands the lighting's inputs to src/dx6; the render thread (core
 *   1 on the Vita) lights the draw's own copy of those vertices, with the
 *   same arithmetic, when the draw's vertices are still those copied. */
#ifndef SR2_GFX_NATIVE_H
#define SR2_GFX_NATIVE_H
#include <stdint.h>
#include "hal.h"

/* MGameGL's sphere test 0x10003e30, published by its module for exe 0x452af0
 * (exe/visibility.c): when the method it is
 * about to call is that lifted function, its routine is called straight
 * away, without the lifted function's entry and the module's dispatcher
 * (the same state either way: the entry only hands the registers over).
 * Set by the routine itself. In check builds too: exe 0x452570, which runs
 * them, is checked whole against its lifted code. */
#if defined(SR2_GAME_HLE)
#define SR2_HLE_DIRECT 1
extern void (*sr2_hle_e30_lifted)(void);
extern int (*sr2_hle_e30_native)(void);
/* the same test's verdict alone (0, 1, 2) on the sphere at p with that far,
 * nothing of the machine written; *reached: it got to the side planes
 * (0x10003bf0's call); -1 when the scratch overlaps the sphere or the matrix */
extern int (*sr2_hle_e30_verdict)(uint32_t p, float far, int *reached);
/* the verdicts of the entries [0, last) of exe 0x452570's list at ents (24
 * bytes each) with a model, into its table at tab (+8 + 4i); the matrix and
 * planes read once; -1 when the table could overlap what is read (nothing
 * written); *count the entries tested, *reached one got to the side planes */
extern int (*sr2_hle_e30_batch)(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count);
/* the same, from the verdicts core 2 made a frame early (D14, fast builds only:
 * MGameGL/cull.c « The deferred verdicts », option vis_defer); -1: not usable
 * this frame (nothing written), e30_batch then */
extern int (*sr2_hle_e30_defer)(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count);
/* MGameGL's device methods 0x1000fa80, 0x10003da0, 0x10003970, 0x10003990, 0x1000f1d0,
 * 0x1000f160, 0x1000f250 and 0x10003a80, run natively for exe 0x454cf0 (MGameGL/device.c):
 * va the method, sp its return slot; 1 done, 0 not one of them */
extern int (*sr2_hle_gl_method_at)(uint32_t va, uint32_t sp);
#endif
#if defined(SR2_GAME_HLE) && !defined(SR2_GAME_HLE_CHECK)
#define SR2_NATIVE_BG 1
#define SR2_DEFER_LIGHT 1
#define SR2_FREEZE_SCENERY 1
#define SR2_NATIVE_SPRITES 1
#define SR2_NATIVE_GRID 1
#define SR2_NATIVE_QUADS 1
#endif

/* an option read once (hal_option) */
#define GFX_NATIVE_ON(name)                     \
    ({                                          \
        static int on_ = -1;                    \
        if (on_ < 0)                            \
            on_ = hal_option(name, 1) != 0;     \
        on_;                                    \
    })

/* src/dx6/d3d.c: the picture at guest address src (565 rows of `stride`
 * bytes, w x h), drawn at the next Unlock of the render target in place of
 * what the lock's memory holds; blurred: the side bars carry the picture
 * blurred and dimmed (Title.dll's screens), else its corner pixel (the
 * exe's). */
void d3d_native_bg(uint32_t src, uint32_t w, uint32_t h, uint32_t stride, int blurred);
/* src/dx6/d3d.c: the 32-byte vertices at [lo, hi) of guest memory are a copy
 * of those at src, unlit; a later draw of a part of them still equal to src
 * gets fn(snap, vertex) on each vertex of its own copy, where the draw runs.
 * snap (n bytes) is copied. to_gpu, when the `light_shader` option asks for
 * it: the same lighting as GPU uniforms (hal.h), 0 when it cannot be (fn then
 * lights on the CPU). 0: not taken (no display): light them now. */
/* src/dx6/d3d.c: the draws made until the next call take their vertices from
 * a model's own data, [v0, v1) and indices [i0, i1) (MGameGL 0x1000d440's
 * pre-lit branch): the scenery may be frozen (`freeze`, d3d.c); 0, 0, 0, 0
 * ends it */
void d3d_static_hint(uint32_t v0, uint32_t v1, uint32_t i0, uint32_t i1);
/* src/dx6/d3d.c: the n 32-byte vertices at verts were recoloured (exe
 * 0x4810b0's fades): a frozen mesh stays frozen, its colours sent with its
 * next draw */
void d3d_fade_hint(uint32_t verts, uint32_t n);
/* src/dx6/d3d/freeze.c: a game writer of model vertices is about to rewrite [lo, lo + bytes): the
 * meshes there taken as new at their next draw (exe 0x482080) */
void d3d_vertices_written(uint32_t lo, uint32_t bytes);
/* src/dx6/d3d/freeze.c: [v, v + bytes) is rewritten every step: the meshes on its pages never
 * frozen (exe 0x414840, 0x484a50, 0x459610, Champagn's, MGameGL 0x10003fb0) */
void d3d_vertices_mobile(uint32_t v, uint32_t bytes);
/* src/dx6/d3d/freeze.c: the n 32-byte vertices at verts are to take src/game/color.c's
 * mesh_color_fade(from, to, t), made where they are drawn; 1 taken (their colours are left
 * unwritten until a reader on the game's thread makes them, d3d_fade_flush), 0 not */
int d3d_fade_defer(uint32_t verts, uint32_t from, uint32_t to, uint32_t n, float t);
/* the handed-over fades of the meshes meeting [lo, hi) made in guest memory now */
void d3d_fade_flush(uint32_t lo, uint32_t hi);
/* src/dx6/d3d.c (fast builds): a draw of n XYZRHW vertices made by gen(payload) where the draw
 * runs (the render thread): the sprite pass's native draw (exe/sprites.c, docs/design.md D14) */
typedef void (*d3d_vgen)(const void *payload, uint8_t *out, uint32_t nv);
void d3d_draw_gen(uint32_t prim, uint32_t fvf, uint32_t nv, d3d_vgen gen, const void *payload, uint32_t bytes);
/* the same with ni 16-bit indices after the vertices gen makes, XYZRHW or XYZ vertices */
void d3d_draw_gen_indexed(uint32_t prim, uint32_t fvf, uint32_t nv, uint32_t ni, d3d_vgen gen, const void *payload, uint32_t bytes);
/* src/dx6/d3d.c (fast builds): a stretch of draws captured (exe/scene_rec.c; dx6.h says the same):
 * the headers sent as a frozen header alone, each after its size (4 bytes), the counts of the
 * draws, of those headers and of the state changes in the stretch; the camera fields' offsets */
#define D3D_CAPTURE_BYTES 65536
#define D3D_CAPTURE_DRAWS 256
typedef struct {
    uint32_t prim, fvf, verts, nv, idx, ni;     /* a d3d_draw's arguments */
    uint32_t hint[4];                           /* d3d_static_hint at that draw (the freeze needs it) */
} d3d_draw_args;
typedef struct {
    uint32_t calls, heads, changes, bytes;
    uint32_t world_at, epoch_at, lights_at;
    uint32_t lit, nargs;                        /* the lit draws; the draws' arguments kept (args) */
    uint32_t first;                             /* the first change: a render state, 256 the texture, 257 the viewport, 30x a transform */
    uint32_t xforms;                            /* the transforms set, changed or not (not in the state's digest) */
    uint64_t dig;                               /* d3d_state_digest at the stretch's start */
    const d3d_draw_args *args;
} d3d_capture_info;
uint64_t d3d_state_digest(void);
void d3d_capture_begin(void);
const uint8_t *d3d_capture_end(d3d_capture_info *ci);
const char *d3d_capture_field(uint32_t off);
void d3d_get_transform(uint32_t type, float *m);
/* the same, counted by who reads (src/dx6/d3d/freeze.c: 3 the lit path, 4 lifted draw paths, 5 flagged) */
void d3d_fade_flush_why(uint32_t lo, uint32_t hi, int why);
int d3d_defer_light(uint32_t lo, uint32_t hi, uint32_t src, void (*fn)(const void *snap, uint8_t *vertex),
                    int (*to_gpu)(const void *snap, hal_light *out), const void *snap, uint32_t n, int direct);
/* src/dx6: the guest address of its Direct3D device's vtable (0 before DirectDraw is made);
 * a method of a device with that vtable is src/dx6's own (dx6.c dev_*), which MGameD3D's
 * routines call without the import's lookup and shim (MGameD3D/draw.c). Not a picture
 * change: the same call, the same results. */
uint32_t dx6_device_vtable(void);
int dx6_recording(void);                        /* the ddraw record (dxrec.c) is on: go through the shims */
void d3d_draw(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni);
void d3d_transform(uint32_t type, const float *m);
#endif
