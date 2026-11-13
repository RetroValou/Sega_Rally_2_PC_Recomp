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
    /* d3d_draw's time split (2026-11-11, owner: what makes WK_DX6_DRAW_NS), ns a frame,
     * sampled on one draw in four and scaled (WORK_LAP) */
    WK_D_LITOF_NS,      /* light_of and lit_read_from: is it a lit draw, read from where */
    WK_D_REC_NS,        /* the viewport, the matrices (multiplied when changed), the lights' snapshot */
    WK_D_STATE_NS,      /* draw_state: the render states into the draw's state, the texture (its upload if changed) */
    WK_D_FZ_NS,         /* fz_decide: the frozen scenery's lookup and checks */
    WK_D_FADE_NS,       /* the handed-over fades: found, made or sent */
    WK_D_COPY_NS,       /* the job's space and the copies of the header, vertices and indices */
    WK_D_LSTILL_NS,     /* light_still: a deferred-lit draw's vertices compared with their source */
    WK_STATE_CALLS,     /* SetRenderState, SetTexture, SetTransform reaching src/dx6 */
    WK_TEX_CHANGES,     /* draws whose texture is not the previous draw's */
    WK_WVP_MULS,        /* draws that multiplied the matrices again (one changed); 0 since the
                           products moved to the render thread (2026-11-11) */
    WK_FZ_PRE_NS,       /* fz_decide's split (sampled as above): the next frame's prefetch */
    WK_FZ_LIT_NS,       /* a lit draw's source and the banned sources' table */
    WK_FZ_PROBE_NS,     /* the frozen scenery's hash table probed */
    WK_FZ_FADEGEN_NS,   /* the fades' generation table (fade_gen) */
    WK_FZ_REST_NS,      /* the dirty marks and the decision */
    /* the game thread's phase, sampled from core 2 (sampler.c, ~4 000 times a second): the
     * samples of each phase in this frame. No clock on the game's thread: it only stores its
     * phase (PHASE below) as it goes; a sample may fall in the neighbouring frame's line */
    WK_PH_GAME,         /* the lifted game, its HLE routines, every host call not named below */
    WK_PH_D_LITOF,      /* d3d_draw's steps, as the WK_D_* laps above */
    WK_PH_D_REC,
    WK_PH_D_STATE,
    WK_PH_D_FZ,
    WK_PH_D_FADE,
    WK_PH_D_COPY,
    WK_PH_D_LSTILL,
    WK_PH_HARNESS,      /* the bench's own work at a step */
    WK_PH_WAIT,         /* waiting for the render thread */
    WK_COUNT
};
#define WK_PH_COUNT (WK_COUNT - WK_PH_GAME)

#define WK_NAMES "fade_calls,fades,fade_verts,fade_sverts,fade_cold_ns,fade_hot_ns,mesh_prelit,mesh_lit," \
                 "lit_verts,draws,draw_verts,draw_frozen,copy_bytes,draw_lit,tex_uploads,tex_bytes,blt_pixels," \
                 "vis_entries,sprite_items,grid_items,dx6_draw_ns,dx6_surf_ns,dx6_present_ns,list_bytes,list_grows," \
                 "fz_new,cmp_bytes,d_litof_ns,d_rec_ns,d_state_ns,d_fz_ns,d_fade_ns,d_copy_ns,d_lstill_ns," \
                 "state_calls,tex_changes,wvp_muls,fz_pre_ns,fz_lit_ns,fz_probe_ns,fz_fadegen_ns,fz_rest_ns," \
                 "ph_game,ph_litof,ph_rec,ph_state,ph_fz,ph_fade,ph_copy,ph_lstill,ph_harness,ph_wait"

#ifdef SR2_WORK
extern uint32_t sr2_work[WK_COUNT];     /* platform/common/harness.c */
extern uint32_t sr2_work_clk_ns;        /* one clock read's cost, taken off each timing (harness.c) */
static inline uint32_t sr2_work_net(uint64_t d)  /* a timing less the clock read it holds */
{
    return d > sr2_work_clk_ns ? (uint32_t)(d - sr2_work_clk_ns) : 0;
}
uint64_t sr2_work_ns(void);             /* a monotonic clock in nanoseconds */
#define WORK_ADD(k, n) (sr2_work[(k)] += (uint32_t)(n))
extern volatile uint8_t sr2_phase;      /* the game thread's phase (WK_PH_*), read by sampler.c */
#define PHASE(p) (sr2_phase = (uint8_t)((p) - WK_PH_GAME))
#define WORK_T0(t) const uint64_t t = sr2_work_ns()
#define WORK_NS(k, t) (sr2_work[(k)] += sr2_work_net(sr2_work_ns() - (t)))
/* laps, on one call in four (the clock is a system call on the PS Vita: eight a draw would
 * slow the frame it measures): WORK_T0V(t) starts them (t 0 when this call is not sampled),
 * WORK_LAP(k, t) adds four times the time since t into k and moves t to now. Off unless
 * options.txt `work_laps=1` (sr2_work_laps, harness.c): even sampled, a draw's laps read the
 * clock ~15 times (~1 us each), ~3.5 us a draw on average, ~1.5 ms of a 430-draw frame that
 * the release does not have; the ph_* columns give d3d_draw's split without a clock
 * (study/vita-optimisation.md « run27 »). Their columns then stay 0. */
extern uint32_t sr2_work_lap_n, sr2_work_lap_on, sr2_work_laps;
#define WORK_T0V(t) uint64_t t = (sr2_work_lap_on = sr2_work_laps && !(++sr2_work_lap_n & 3)) ? sr2_work_ns() : 0
/* laps inside a call WORK_T0V timed: sampled with it (the same draw) */
#define WORK_T0S(t) uint64_t t = sr2_work_lap_on ? sr2_work_ns() : 0
#define WORK_LAP(k, t)                                  \
    do {                                                \
        if (t) {                                        \
            const uint64_t n_ = sr2_work_ns();          \
            sr2_work[(k)] += 4 * sr2_work_net(n_ - (t));\
            (t) = n_;                                   \
        }                                               \
    } while (0)
#else
#define WORK_ADD(k, n) ((void)0)
#define PHASE(p) ((void)0)
#define WORK_T0(t) ((void)0)
#define WORK_NS(k, t) ((void)0)
#define WORK_T0V(t) ((void)0)
#define WORK_T0S(t) ((void)0)
#define WORK_LAP(k, t) ((void)0)
#endif

#endif
