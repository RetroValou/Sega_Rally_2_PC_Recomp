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
 * this frame (nothing written), e30_batch then. marks: the entries exe 0x4527c0
 * rewrote (its ecx) since the last job was posted, emptied when one is posted */
#define SR2_VIS_MARKS 64
typedef struct {
    uint32_t n;                                 /* > SR2_VIS_MARKS: more than a[] holds */
    uint32_t a[SR2_VIS_MARKS];
} sr2_vis_marks;
extern int (*sr2_hle_e30_defer)(uint32_t ents, uint32_t last, uint32_t tab, float far, int *reached, uint32_t *count,
                                sr2_vis_marks *marks);
/* MGameGL's device methods 0x1000fa80, 0x10003da0, 0x10003970, 0x10003990, 0x1000f1d0,
 * 0x1000f160, 0x1000f250 and 0x10003a80, run natively for exe 0x454cf0 (MGameGL/device.c):
 * va the method, sp its return slot; 1 done, 0 not one of them */
extern int (*sr2_hle_gl_method_at)(uint32_t va, uint32_t sp);
/* any routine of MGameGL (beyond those above, through its dispatcher) and of MGameD3D, by the
 * address a vtable holds, from another module's native code: sp the return slot (written); 1 done,
 * 0 not one (nothing changed). MGameD3D's set when its slots are made (2026-11-18) */
extern int (*sr2_hle_d3d_method_at)(uint32_t va, uint32_t sp);
/* the scenery's skip, a lit item (MGameGL/mesh.c lit_prep; fast builds): what mesh_draw writes for
 * the type-0xa mesh at `mesh` up to its draw, and its lighting handed to src/dx6 (d3d_defer_light);
 * s a free stack slot for a call. 1 done, 0 not such a mesh (nothing written). Set by mesh_draw */
extern int (*sr2_hle_lit_prep)(uint32_t mesh, uint32_t s);
#endif
#if defined(SR2_GAME_HLE) && !defined(SR2_GAME_HLE_CHECK)
#define SR2_NATIVE_BG 1
#define SR2_DEFER_LIGHT 1
#define SR2_FREEZE_SCENERY 1
#define SR2_NATIVE_SPRITES 1
#define SR2_NATIVE_GRID 1
#define SR2_NATIVE_QUADS 1
#define SR2_SKY_FAR 1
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
 * lights on the CPU); sphere, when not NULL, the draw's vertices' bounding sphere
 * (x, y, z, radius, as the vertices give them): the point lights out of its reach
 * left out (`light_cull`). 0: not taken (no display): light them now. */
/* src/dx6/d3d.c: the draws made until the next call take their vertices from
 * a model's own data, [v0, v1) and indices [i0, i1) (MGameGL 0x1000d440's
 * pre-lit branch): the scenery may be frozen (`freeze`, d3d.c); 0, 0, 0, 0
 * ends it */
void d3d_static_hint(uint32_t v0, uint32_t v1, uint32_t i0, uint32_t i1);
/* src/dx6/d3d.c: this frame draws a race's scenery (exe 0x452570, the scene list: races only):
 * draw_far's fog ends before the scenery's draw distance in those frames (the fade into the fog) */
/* src/dx6/d3d.c: draw_far's factor */
float d3d_far_factor(void);
float d3d_far_factor_max(void);
/* src/dx6/d3d/detail.c: draw_far asked; d3d_sections_test set by the course's section walks around
 * their sphere test (exe 0x47b8b0, 0x47bb00): MGameGL's 0x10003da0 then takes its far by draw_far */
int d3d_far_on(void);
extern int d3d_sections_test;
float d3d_course_lod_k(void);           /* src/dx6/d3d.c: course_lod and lod_far as set */
float d3d_car_lod_k(void);
/* src/dx6/d3d.c: the n 32-byte vertices at verts were recoloured (exe
 * 0x4810b0's fades): a frozen mesh stays frozen, its colours sent with its
 * next draw */
void d3d_fade_hint(uint32_t verts, uint32_t n);
/* src/dx6/d3d/detail.c: the draws until the next call are the course sky's layer `layer` (1 the
 * dome, 2 the clouds, 3 the band at the horizon; exe 0x4811e0), 0 none: with draw_far above 100 %
 * they go to the far depth (option sky_far) */
void d3d_sky_layer(int layer);
/* src/dx6/d3d/freeze.c: a game writer of model vertices is about to rewrite [lo, lo + bytes): the
 * meshes there taken as new at their next draw (exe 0x482080) */
void d3d_vertices_written(uint32_t lo, uint32_t bytes);
/* src/dx6/d3d/freeze.c: [v, v + bytes) is rewritten every step: the meshes on its pages never
 * frozen (exe 0x414840, 0x484a50, 0x459610, Champagn's, MGameGL 0x10003fb0) */
void d3d_vertices_mobile(uint32_t v, uint32_t bytes);
/* the scenery's skip (src/dx6/d3d/skip.c, docs/game/hle/exe/scene_skip.md; fast builds): an item's
 * draws captured, kept when all frozen and nothing changed; sent again from the record when the
 * freeze still holds them (1), else nothing sent (0); the state's digest at the item's start */
void d3d_capture_begin(void);
int d3d_capture_end(uint32_t item);
int d3d_replay(uint32_t item, int (*prep)(uint32_t, uint32_t), uint32_t a, uint32_t b);
extern int sr2_lit_study;
extern int sr2_skip_lit;                        /* scene_skip_lit: lit items kept (their lighting made by the prep) */
void d3d_study_add(int k, uint64_t ns);
void d3d_capture_parts(uint64_t *draw_ns, uint64_t *snap_ns);
void d3d_capture_stats(uint32_t *calls, uint32_t *kept, uint32_t *lit_frozen, uint32_t *lit_other, uint32_t *changes);
uint64_t d3d_state_digest(void);
/* scene_cache (2026-11-28, src/dx6/d3d/skip.c « the compact cache »): an unlit item's kept draws in the
 * caller's own record. d3d_capture_take ends the capture: the draws kept (all frozen headers alone,
 * unlit, nothing changed), at most max, or -1; d3d_kept_gen the freeze's generation (a kept draw
 * checked under one generation needs no check while it stays); d3d_kept_check 1 when every kept
 * draw is still the freeze's (fz_decide's view); d3d_kept_send sends them as d3d_draw would (1), or
 * nothing (0: a fade handed over them, or in the lit path's output) */
typedef struct {
    uint8_t prim, stride, fade, lit;            /* lit: lit where it runs (its vertices the lighting's output at out) */
    uint16_t nv, ni, id, pad2;
    uint32_t fvf, verts, idx, vb, ib, out;
    void *e;
} d3d_kept;
typedef struct { uint32_t lo, hi, src, direct; } d3d_kept_light;   /* a lit item's one lighting (lo 0: unlit) */
int d3d_capture_take(d3d_kept *out, int max, d3d_kept_light *L);
/* the course drawn natively (4a, course_native): the captured draws' common draw state (the
 * hal_draw_state's part the game's thread decides), D3D_KEPT_STATE bytes; 1 when every draw had the
 * same and it is opaque (drawn sorted by texture on the render thread) */
#define D3D_KEPT_STATE 64
int d3d_capture_state(uint8_t *state);
/* 4b: a pass's natively drawn nodes as one render-thread job, with that state, the world matrix, the
 * pass's viewport and depth range of now, and its fog: now's when use_now (an item of the pass was
 * drawn just before: the fog's range is set by the items' own draws), else the last pass's. Begin, add each node (1 queued, 0 not drawn this frame), end (sent) */
int d3d_course_begin(int use_now);
int d3d_course_add(const d3d_kept *d, int n, const uint8_t *state);
int d3d_course_ok(const d3d_kept *d, int n);       /* F2: 1 when add would take them now (faded ones too) */
void d3d_course_end(void);
void d3d_capture_why(char *buf, size_t n);
uint32_t d3d_kept_gen(void);
int d3d_kept_check(const d3d_kept *d, int n);
/* a lit item (L->lo set): prep(a, b) first (MGameGL's lit_prep: mesh_draw's writes to its draw and the
 * lighting with the lights of now), which must leave the record's lighting range, every draw in it */
int d3d_kept_send(const d3d_kept *d, int n, const d3d_kept_light *L, int (*prep)(uint32_t, uint32_t), uint32_t a, uint32_t b);
int d3d_kept_sendable(const d3d_kept *d, int n);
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
/* the same, counted by who reads (src/dx6/d3d/freeze.c: 3 the lit path, 4 lifted draw paths, 5 flagged) */
void d3d_fade_flush_why(uint32_t lo, uint32_t hi, int why);
/* the lighting's snapshot (n bytes) is written by fill(dst, arg) straight into the command list */
int d3d_defer_light(uint32_t lo, uint32_t hi, uint32_t src, void (*fn)(const void *snap, uint8_t *vertex),
                    int (*to_gpu)(const void *snap, hal_light *out, const float *sphere), void (*fill)(void *dst, int arg), int arg, uint32_t n,
                    int direct);
/* the draw capture (src/dx6/d3d/drawcap.c, study builds): a host function handed to src/dx6
 * named, so that a capture made on the PC replays on the console (study/vita_drawbench) */
#ifndef D3D_CAP_NAME
#if defined(SR2_DRAWCAP) || defined(SR2_DRAWBENCH)
void d3d_cap_name(const char *name, const void *fn);
#define D3D_CAP_NAME(f) \
    static void __attribute__((constructor)) d3d_cap_name_##f(void) { d3d_cap_name(#f, (const void *)(uintptr_t)(f)); }
#else
#define D3D_CAP_NAME(f)
#endif
#endif
/* src/dx6: the guest address of its Direct3D device's vtable (0 before DirectDraw is made);
 * a method of a device with that vtable is src/dx6's own (dx6.c dev_*), which MGameD3D's
 * routines call without the import's lookup and shim (MGameD3D/draw.c). Not a picture
 * change: the same call, the same results. */
uint32_t dx6_device_vtable(void);
int dx6_recording(void);                        /* the ddraw record (dxrec.c) is on: go through the shims */
void d3d_draw(uint32_t prim, uint32_t fvf, uint32_t verts, uint32_t nv, uint32_t idx, uint32_t ni);
void d3d_transform(uint32_t type, const float *m);
/* src/dx6: the device's SetRenderState and SetTexture (stage 0) work, for MGameD3D's state
 * methods when the device is src/dx6's own (MGameD3D/state.c) */
void d3d_render_state(uint32_t state, uint32_t value);
void dx6_set_texture0(uint32_t t);
#endif
