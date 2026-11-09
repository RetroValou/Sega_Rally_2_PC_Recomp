/* work.h — per-frame work counters for the bench (TODO 4c).
 *
 * With SR2_WORK (the Vita's BENCH=1, Linux's WORK=1) src/hle and src/dx6 add
 * to these counters what a frame does: vertices faded, meshes drawn by path,
 * bytes copied for the render thread, textures uploaded... The bench harness
 * (platform/common/harness.c) writes them as columns of bench.csv, one line a
 * frame, and clears them; study/tools/vita_bench.py `work` fits the frame's
 * time against them. Without SR2_WORK every WORK_ADD is nothing.
 *
 * Counters only: no game state is read or written by them, and the timed
 * re-run of 0x4810b0's blends (WK_FADE_*_US) writes a scratch buffer of its
 * own, never guest memory. */
#ifndef SR2_WORK_H
#define SR2_WORK_H
#include <stdint.h>

enum {
    WK_FADE_CALLS,      /* exe 0x4810b0 calls */
    WK_FADES,           /* of those, the ones that blend a mesh's colours */
    WK_FADE_VERTS,      /* vertices blended */
    WK_FADE_SVERTS,     /* vertices of the sampled fades (1 in 16 with 16 vertices or more) */
    WK_FADE_COLD_NS,    /* the sampled fades' loop, timed as it runs (cache as the game leaves it) */
    WK_FADE_HOT_NS,     /* the same blends again at once into a scratch buffer (cache warm) */
    WK_MESH_PRELIT,     /* MGameGL 0x1000d440: pre-lit branch (native) */
    WK_MESH_LIT,        /* MGameGL 0x1000d440: lit branch (lifted) */
    WK_LIT_VERTS,       /* MGameGL 0x1000cce0: vertices through the lighting loop */
    WK_DRAWS,           /* src/dx6 d3d_draw calls */
    WK_DRAW_VERTS,      /* their vertices */
    WK_DRAW_FROZEN,     /* drawn from the frozen scenery (header only) */
    WK_COPY_BYTES,      /* vertex and index bytes copied into the render thread's jobs */
    WK_DRAW_LIT,        /* draws lit where they run (defer_light) */
    WK_TEX_UPLOADS,     /* textures handed to the render thread */
    WK_TEX_BYTES,       /* their bytes */
    WK_BLT_PIXELS,      /* Surface4::Blt destination pixels */
    WK_VIS_ENTRIES,     /* exe 0x452570: scene entries tested */
    WK_SPRITE_ITEMS,    /* exe 0x454cf0: items asked for */
    WK_GRID_ITEMS,      /* exe 0x454500 and 0x4547b0: items placed on the grid */
    /* src/dx6's own work on the game's thread (the first race's isolated peaks,
     * study/vita-optimisation.md « champ10_1's first race »: the same guest calls
     * as their neighbours, so host work) */
    WK_DX6_DRAW_NS,     /* inside d3d_draw (the state, the texture's upload, the freeze, the copy) */
    WK_DX6_SURF_NS,     /* inside d3d_surface_locked and d3d_surface_written (Lock, Unlock, Blt) */
    WK_DX6_PRESENT_NS,  /* inside d3d_present before the hand-over (vstat, the pending textures) */
    WK_LIST_BYTES,      /* bytes recorded into the render thread's command list */
    WK_LIST_GROWS,      /* times that list was made larger (a realloc and a copy) */
    WK_FZ_NEW,          /* draws newly frozen (their vertices kept by the render thread) */
    WK_CMP_BYTES,       /* guest bytes compared or hashed on the game's thread (light_still, the probation) */
    WK_COUNT
};

#define WK_NAMES "fade_calls,fades,fade_verts,fade_sverts,fade_cold_ns,fade_hot_ns,mesh_prelit,mesh_lit," \
                 "lit_verts,draws,draw_verts,draw_frozen,copy_bytes,draw_lit,tex_uploads,tex_bytes,blt_pixels," \
                 "vis_entries,sprite_items,grid_items,dx6_draw_ns,dx6_surf_ns,dx6_present_ns,list_bytes,list_grows," \
                 "fz_new,cmp_bytes"

#ifdef SR2_WORK
extern uint32_t sr2_work[WK_COUNT];     /* platform/common/harness.c */
uint64_t sr2_work_ns(void);             /* a monotonic clock in nanoseconds */
#define WORK_ADD(k, n) (sr2_work[(k)] += (uint32_t)(n))
#define WORK_T0(t) const uint64_t t = sr2_work_ns()
#define WORK_NS(k, t) (sr2_work[(k)] += (uint32_t)(sr2_work_ns() - (t)))
#else
#define WORK_ADD(k, n) ((void)0)
#define WORK_T0(t) ((void)0)
#define WORK_NS(k, t) ((void)0)
#endif

#endif
