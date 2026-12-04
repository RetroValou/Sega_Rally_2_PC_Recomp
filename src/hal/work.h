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
    WK_FZ_HASH_NS,      /* the other ends of fz_decide: a lit mesh's probation hash, a mobile or banned
                           draw, a new id (2026-11-14: ~0.8 ms of run52's town was in none of the laps) */
    WK_DIVS,            /* 32-bit integer divisions, every thread (the PS Vita's fastdiv.c; 0 elsewhere) */
    WK_MEM_SMALL,       /* memcpy / memmove calls of 64 bytes or less, every thread (the Vita's fastmem.c) */
    WK_MEM_BIG,         /* the larger ones */
    WK_MEMCMP,          /* memcmp calls */
    /* the draws by the scene's flow that made them (src/hle/exe/scene.c's tags, as SCENETAG's) */
    WK_DR_COURSE,       /* exe 0x46cfc0's items: the course's nodes */
    WK_DR_SCENE,        /* the sorted items and the buckets (0x47b610, 0x47b7a0): the scenery, the cars */
    WK_DR_OTHER,        /* outside the scene's pass, or the rest of 0x47bed0 */
    WK_FZ_HELD,         /* meshes ready to freeze held to a later frame (fz_new_max) */
    /* course_bake (2026-11-28, performance-facts §4z10: why it is slower) */
    WK_SK_TRIED,        /* scenery items scene_skip looked at (sk_before) */
    WK_SK_SENT,         /* of those, sent from their record (d3d_replay done) */
    WK_SK_REFUSED,      /* refused by a kept draw's check (d3d_replay: drawn as before) */
    WK_SK_KEPT,         /* records made or made again (d3d_capture_end kept the item) */
    /* the vertex and index bytes core 0 copied into the list (WK_COPY_BYTES' whole draws, 2026-12-04),
     * by the freeze's verdict on the draw (src/dx6/d3d/freeze.c STW_*, in that order): turned off,
     * not a model's own data, a refilled or mobile buffer, no slot, mobile, no room, changed, (frozen:
     * none), lit and changed, on probation, newly frozen (copied once), no id left, not decided; then
     * pages the game rewrites every step (d3d_vertices_mobile), the native draws' payloads (d3d_draw_gen)
     * and a frozen mesh's new fade colours (8 bytes a vertex) */
    WK_NF_OFF, WK_NF_NOSTATIC, WK_NF_BANNED, WK_NF_NOSLOT, WK_NF_MOBILE, WK_NF_FULL, WK_NF_DIRTY, WK_NF_FROZEN,
    WK_NF_LITCHG, WK_NF_PROB, WK_NF_NEW, WK_NF_IDSOVER, WK_NF_NONE, WK_NF_MOBPG, WK_NF_GEN, WK_NF_FADE,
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
                 "state_calls,tex_changes,wvp_muls,fz_pre_ns,fz_lit_ns,fz_probe_ns,fz_fadegen_ns,fz_rest_ns,fz_hash_ns,divs,mem_small,mem_big,memcmps," \
                 "dr_course,dr_scene,dr_other,fz_held," \
                 "sk_tried,sk_sent,sk_refused,sk_kept," \
                 "nf_off,nf_nostatic,nf_banned,nf_noslot,nf_mobile,nf_full,nf_dirty,nf_frozen,nf_litchg,nf_prob,nf_new," \
                 "nf_idsover,nf_none,nf_mobpg,nf_gen,nf_fade," \
                 "ph_game,ph_litof,ph_rec,ph_state,ph_fz,ph_fade,ph_copy,ph_lstill,ph_harness,ph_wait"

/* The render thread's own counters (core 1 on the PS Vita; 2026-11-13, owner: « when 3D
 * models appear or change, core 1 coughs »): written by that thread only, never cleared;
 * the harness writes each frame's increase as bench.csv's r_* columns (a uint32 difference:
 * a wrap is harmless). The render thread runs about a frame behind, so a line's r_* are the
 * work core 1 did during that frame's interval (mostly the frame before's list). Times are
 * in ns, the clock's own cost taken off (sr2_work_net). Only rare events are timed, plus one
 * clock pair a list and one draw in eight of the frozen copies' check (scaled). */
enum {
    WR_BUSY_NS,         /* carrying out the frame's lists (gfx_thread.c) */
    WR_FZ_NS,           /* fz_raw: a frozen draw's copy checked against the game's bytes (sampled 1 in 8, x8) */
    WR_FZ_CMP_BYTES,    /* the bytes that check compared (vertices and indices) */
    WR_FZ_KEEP,         /* frozen copies made (fz_mode 1: a malloc and a copy) */
    WR_FZ_KEEP_NS,      /* their time */
    WR_CONV_VERTS,      /* vertices converted for the platform (copy_all and the per-vertex loop) */
    WR_CONV_KEPT_VERTS, /* vertices drawn from a kept conversion (no conversion) */
    WR_CONV_PUT,        /* conversions kept (fz_conv_put) */
    WR_CONV_PUT_NS,     /* their time (the allocation, or its reuse, and the copy) */
    WR_CONV_REUSE,      /* of those, kept in the former allocation (no free, no malloc) */
    WR_FADE_COPY,       /* fades made in a frozen copy (fz_mode 4 and 5) */
    WR_GPU_UP,          /* frozen meshes uploaded to GPU buffers (gfx_gl.c, plan 2b) */
    WR_GPU_UP_BYTES,    /* their bytes (vertices and indices) */
    WR_GPU_UP_NS,       /* their time (glGenBuffers and glBufferData) */
    WR_GPU_FREE,        /* GPU copies given up (a recoloured or replaced mesh) */
    WR_RUN_HITS,        /* merged runs drawn from their GPU buffers (run_vbo, static.c) */
    WR_RUN_MADE,        /* runs put in GPU buffers */
    WR_RUN_MADE_NS,     /* their time (the arrays made, glGenBuffers, glBufferData) */
    WR_RUN_MISS,        /* merged runs of small frozen meshes not drawn from buffers (new or changed) */
    /* core 1 split by part (platform/gl/gfx_gl.h SR2_DS_*; diagnostics bench builds, options.txt
     * `c1split=N`: one list in N timed, 2026-12-04): exclusive ns, the clock reads taken off */
    /* the bytes handed to vitaGL as client arrays (it copies them into its own memory inside the draw
     * call, ~3.5 us a KB on the console: performance-facts §1b), and core 1's own copies (2026-12-04) */
    WR_CL_DRAWS,        /* draws from client arrays */
    WR_CL_VBYTES,       /* their vertices' bytes (nv x stride) */
    WR_CL_IBYTES,       /* their indices' bytes */
    WR_CL_LIT_VBYTES,   /* of the vertices, lit by the GPU (48-byte vertices with the normal) */
    WR_CL_2D_VBYTES,    /* of the vertices, pretransformed (xform 2) */
    WR_CL_MERGED,       /* draws joined from held ones (merge_draws) */
    WR_CL_MERGE_COPY,   /* bytes those joins copied (runs not in place) */
    WR_CL_LITBUF,       /* bytes of frozen copies copied to be lit on the CPU (d3d.c lit_buf) */
    WR_CL_HELD_V,       /* vertex bytes copied into the held run (not written there by d3d.c: kept conversions...) */
    WR_CL_HELD_I,       /* index bytes copied into the held run */
    /* the vertex bytes given to gfxgl_draw (not from a GPU buffer), by where they come from (sr2_draw_src) */
    WR_CL_IN_KEPT,      /* a frozen mesh's kept conversion (not in a buffer: small, young or banned) */
    WR_CL_IN_FZ,        /* frozen, converted again (newly frozen, fades, CPU lighting) */
    WR_CL_IN_GEN,       /* made on core 1 (d3d_draw_gen: particles, strips) */
    WR_CL_IN_OTHER,     /* the rest: the game's own vertices each frame */
    WR_CL_IN_LITGPU,    /* of all these, lit by the GPU (48-byte vertices) */
    WR_ST_SMALL,        /* kept conversions refused a buffer (static.c), bytes: under static_min vertices */
    WR_ST_YOUNG,        /*   not yet drawn static_age times in this version */
    WR_ST_BANNED,       /*   banned for the stage (given up twice) */
    WR_ST_SMALL_LIT,    /*   of the small ones, lit by the GPU */
    WR_DS_ON,           /* lists timed by part in this line (0: the r_ds_* below are 0) */
    /* the parts' raw exclusive ns (the clock reads in them: ~2 a region), in gfx_gl.h's SR2_DS_* order */
    WR_DS_OUR,
    WR_DS_BATCH,
    WR_DS_STATE,
    WR_DS_CALL_CL,
    WR_DS_CALL_VB,
    WR_DS_UPLOAD,
    WR_DS_SWAP,
    WR_DS_JOB,
    WR_DS_GEN,
    WR_DS_FADE,
    WR_DS_FZ,
    WR_DS_LIGHT,
    WR_DS_PROD,
    WR_DS_SETUP,
    WR_DS_CONV,
    /* the parts' region counts, the same order (the analysis takes the clock's cost off with them) */
    WR_DN_OUR,
    WR_DN_BATCH,
    WR_DN_STATE,
    WR_DN_CALL_CL,
    WR_DN_CALL_VB,
    WR_DN_UPLOAD,
    WR_DN_SWAP,
    WR_DN_JOB,
    WR_DN_GEN,
    WR_DN_FADE,
    WR_DN_FZ,
    WR_DN_LIGHT,
    WR_DN_PROD,
    WR_DN_SETUP,
    WR_DN_CONV,
    WR_COUNT
};
#define WR_NAMES "r_busy_ns,r_fz_ns,r_fz_cmp_bytes,r_fz_keep,r_fz_keep_ns,r_conv_verts,r_conv_kept_verts," \
                 "r_conv_put,r_conv_put_ns,r_conv_reuse,r_fade_copy,r_gpu_up,r_gpu_up_bytes,r_gpu_up_ns,r_gpu_free,r_run_hits,r_run_made,r_run_made_ns,r_run_miss," \
                 "r_cl_draws,r_cl_vbytes,r_cl_ibytes,r_cl_lit_vbytes,r_cl_2d_vbytes,r_cl_merged,r_cl_merge_copy,r_cl_litbuf,r_cl_held_v,r_cl_held_i,r_cl_in_kept,r_cl_in_fz,r_cl_in_gen,r_cl_in_other,r_cl_in_litgpu,r_st_small,r_st_young,r_st_banned,r_st_small_lit," \
                 "r_ds_on,r_ds_our,r_ds_batch,r_ds_state,r_ds_call_cl,r_ds_call_vb,r_ds_upload,r_ds_swap,r_ds_job,r_ds_gen,r_ds_fade,r_ds_fz,r_ds_light,r_ds_prod,r_ds_setup,r_ds_conv," \
                 "r_dn_our,r_dn_batch,r_dn_state,r_dn_call_cl,r_dn_call_vb,r_dn_upload,r_dn_swap,r_dn_job,r_dn_gen,r_dn_fade,r_dn_fz,r_dn_light,r_dn_prod,r_dn_setup,r_dn_conv"

#ifdef SR2_WORK
extern volatile uint32_t sr2_work_r[WR_COUNT];  /* platform/common/harness.c; the render thread's */
#define WORK_R_ADD(k, n) (sr2_work_r[(k)] += (uint32_t)(n))
#define WORK_R_T0(t) const uint64_t t = sr2_work_ns()
#define WORK_R_NS(k, t) (sr2_work_r[(k)] += sr2_work_net(sr2_work_ns() - (t)))
#else
#define WORK_R_ADD(k, n) ((void)0)
#define WORK_R_T0(t) ((void)0)
#define WORK_R_NS(k, t) ((void)0)
#endif

#ifdef SR2_WORK
extern uint32_t sr2_work[WK_COUNT];     /* platform/common/harness.c */
extern uint32_t sr2_work_clk_ns;        /* one clock read's cost, taken off each timing (harness.c) */
static inline uint32_t sr2_work_net(uint64_t d)  /* a timing less the clock read it holds */
{
    return d > sr2_work_clk_ns ? (uint32_t)(d - sr2_work_clk_ns) : 0;
}
uint64_t sr2_work_ns(void);             /* a monotonic clock in nanoseconds */
#define WORK_ADD(k, n) (sr2_work[(k)] += (uint32_t)(n))
#define WORK_SET(k, n) (sr2_work[(k)] = (uint32_t)(n))
extern uint32_t sr2_scene_tag;          /* src/hle/exe/scene.c's tag of the draw being made */
#define WORK_DRAW_TAG() (sr2_work[sr2_scene_tag == 1u ? WK_DR_COURSE : sr2_scene_tag >= 2u && sr2_scene_tag != 15u ? WK_DR_SCENE : WK_DR_OTHER]++)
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
#define WORK_SET(k, n) ((void)0)
#define WORK_DRAW_TAG() ((void)0)
#define PHASE(p) ((void)0)
#define WORK_T0(t) ((void)0)
#define WORK_NS(k, t) ((void)0)
#define WORK_T0V(t) ((void)0)
#define WORK_T0S(t) ((void)0)
#define WORK_LAP(k, t) ((void)0)
#endif

#endif
