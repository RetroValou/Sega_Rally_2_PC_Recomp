/* hotprobe.h — the per-function probes of the lift (study/vita-optimisation.md
 * A1/A3): forced into every lifted file of a probe build (-include), through
 * pcrecomp's RECOMP_ENTER_EXTRA and RECOMP_ICALL_PROBE (PCR-30). No normal build
 * sees it.
 *
 * Two levels, each its own build (scripts/build_hotprobe.py):
 *
 * SR2_HOTPROBE: where the time goes. Every lifted function keeps a counter and
 *   a shadow call stack; a thread samples that stack (hotprobe.c), so a report
 *   gives each function's own time, its time with its callees, and the time in
 *   each import. The cheap one, for the console.
 *
 * SR2FX on top: what a function does to the game, on the PC only (shadow memory,
 *   4 GB of address space). Every guest access goes through sr2fx_nr/nw
 *   (tools/lifter/probe_effects.py rewrites a copy of the lift). It answers
 *   whether a function, callees included, could leave the game's thread: does
 *   anything outside read what it writes, what does it return, and what must a
 *   snapshot hold for it. */
#ifndef SR2_HOTPROBE_H
#define SR2_HOTPROBE_H
#include <stdint.h>

#ifndef SR2HP_MODULE
#define SR2HP_MODULE "?"
#endif

#define SR2HP_DEPTH 1024
#define SR2FX_MAX_ROOTS 64

typedef struct sr2hp_rec {              /* one lifted function, per module */
    uint32_t va;                        /* its preferred address */
    const char *mod;
    struct sr2hp_rec *next;
    uint32_t id;                        /* 0 until registered */
    uint32_t calls;
    uint32_t self, incl, stamp;         /* the sampler's */
    uint32_t calls_seen;                /* calls at the sampler's last report */
    uint32_t fself, fincl, fmark;       /* the sampler's, in the frame being drawn */
    uint32_t sself, sincl;              /* summed over the slow frames of the window */
    uint32_t in_step, out_step;         /* SR2HP_TAG: calls under the simulation step, and on the game's thread outside it */
#ifdef SR2FX
    uint64_t reads, writes;             /* its own accesses, outside its thread's stack */
    uint64_t stack_writes;
    uint32_t rng_r, rng_w;              /* of the random generator's state */
    uint32_t cls[8];                    /* imports reached, callees included, by class */
    uint32_t threads;                   /* a bit per guest thread that ran it */
    int32_t root;                       /* its bit among the roots, or -1 */
    uint8_t drop;                       /* skipped, the return emulated (SR2FX_DROP) */
    uint8_t drop_set_eax, ret_seen, ret_var, pop_var, fp_var, clobbers;
    uint32_t drop_pop, drop_eax;
    uint32_t ret_n, eax0;               /* eax at return: the first, and whether it varied */
    int32_t pop0, fp0;                  /* esp moved at return, x87 stack moved */
    uint32_t eax_seen[6];               /* the first distinct values */
    uint8_t eax_nseen;
#endif
} sr2hp_rec;

/* the game's thread at each drawn frame's end: its time (hotprobe.c sorts
 * the frame's samples into the slow frames' profile when it was slow) */
void sr2hp_frame_end(uint32_t us);

typedef struct sr2hp_ctx {              /* per guest thread, found through g_recomp_probe_ctx */
    uint32_t depth;                     /* first: host_lite.c reads it (PCR-30) */
    uint32_t no;                        /* the thread's number */
    uint32_t samples;
    uint32_t step_depth;                /* SR2HP_TAG: the depth at which the step (exe 0x470fd0) was last entered, + 1 */
    sr2hp_rec *stack[SR2HP_DEPTH];
#ifdef SR2FX
    uint64_t mask;                      /* the roots inside which this thread runs */
    uint32_t stack_lo, stack_size;
    uint32_t root_esp[SR2FX_MAX_ROOTS]; /* esp at the entry of each active root */
#endif
} sr2hp_ctx;

typedef struct {
    sr2hp_ctx *c;
    uint32_t depth;
#ifdef SR2FX
    sr2hp_rec *r;
    uint64_t mask;
    uint32_t esp, ebx, esi, edi, ebp;
    int fp_top;
#endif
} sr2hp_frame;

extern void *g_recomp_probe_ctx;        /* host_lite.c (PCR-30) */
void sr2hp_register(sr2hp_rec *r);
sr2hp_ctx *sr2hp_new_ctx(void);
extern volatile int sr2hp_tag_on;       /* SR2HP_TAG's step range is running (hotprobe.c) */
void sr2hp_tag(sr2hp_rec *r, sr2hp_ctx *c, uint32_t depth);
void sr2hp_start(void);                 /* the sampling thread (sampler.c's entry calls it) */
void sr2hp_dump(void);                  /* the files, now (harness.c, before its _exit) */

#ifdef SR2FX
void sr2fx_enter(sr2hp_frame *f, sr2hp_rec *r);
void sr2fx_leave(sr2hp_frame *f);
void sr2fx_icall(uint32_t va);
uint32_t sr2fx_nr(uint32_t va, uint32_t n);    /* notes a read of n bytes; returns va */
uint32_t sr2fx_nw(uint32_t va, uint32_t n);    /* a write */
uint32_t sr2fx_nrw(uint32_t va, uint32_t n);   /* both */
void sr2fx_copy(uint32_t dst, uint32_t src, uint32_t n, uint32_t esz, int df);  /* rep movs */
#define sr2fx_rep_movs(d, s, n, e, f) (sr2fx_copy((d), (s), (n), (e), (f)), recomp_rep_movs((d), (s), (n), (e), (f)))

#define RECOMP_TRACK_CALL_SITES 1
#define RECOMP_ICALL_PROBE(va) do { if ((uint32_t)(va) - 0x7F000000u < 0x10000u) sr2fx_icall(va); } while (0)

static inline __attribute__((always_inline)) void sr2hp_leave(sr2hp_frame *f)
{
    sr2fx_leave(f);
}

/* A dropped function: the entry's `ret n` and nothing else, the measurement of
 * "the game does not need this" (the traces say). */
#define SR2FX_DROP_CHECK() \
    if (_hp_rec.drop) { \
        if (_hp_rec.drop_set_eax) eax = _hp_rec.drop_eax; \
        RECOMP_FLAGS_OUT(); esp += 4 + _hp_rec.drop_pop; { RECOMP_REGS_OUT(); return; } \
    }
#define SR2HP_ENTER_MORE() sr2fx_enter(&_hp_f, &_hp_rec)
#define sr2hp_on 1                      /* the effects' build: always on */
static uint32_t sr2hp_ncalls __attribute__((unused));
#else
/* the probe on (options.txt / SR2_OPT_ `hp_mode`, hotprobe.c): when off, a function's entry and return
 * cost a test each and nothing is counted (the run's real times, in the same binary) */
extern volatile int sr2hp_on;
extern uint32_t sr2hp_ncalls;           /* every probed call (and native entry) while on: hotprobe.c's frame counts */
static inline __attribute__((always_inline)) void sr2hp_leave(sr2hp_frame *f)
{
    if (f->c)
        f->c->depth = f->depth;
}
#define SR2FX_DROP_CHECK()
#define SR2HP_ENTER_MORE() ((void)0)
#endif

/* SR2HP_EDGES (a study build, Linux: scripts/build_hotprobe.py --fast --edges, 2026-11-19): each
 * call counted by its caller and callee as the shadow stack shows them (hotprobe_edges.txt at the
 * end). A Game HLE routine entered through its lifted entry is on the stack, so a lifted function
 * whose parent is one was called by native code; a native calling a native directly (a2.2) adds
 * no entry, its callees count under the outer routine. */
#ifdef SR2HP_EDGES
void sr2hp_edge(sr2hp_rec *parent, sr2hp_rec *child);
#define SR2HP_EDGE(c, d, r) do { if ((d) > 0 && (d) <= SR2HP_DEPTH) sr2hp_edge((c)->stack[(d) - 1], (r)); } while (0)
#else
#define SR2HP_EDGE(c, d, r) ((void)0)
#endif

/* One store and three loads more per function than the normal build, plus
 * the counter; the frame's cleanup is what sees every return. SR2HP_ENTER
 * is the probe alone: src/hle/game_hle.h puts its routines after it, so a
 * fast build can be probed too (a routine's native time is its own).
 * sr2hp_on 0 (hotprobe.c, `hp_mode`): only the test and the frame's NULL
 * (2026-11-23, owner: measures without the probe's slowdown, or with it
 * known: hotprobe.c's calibration, study/tools/probe_cost.py). */
#define RECOMP_ENTER_EXTRA(va) SR2HP_ENTER(va)
#define SR2HP_ENTER(va) \
    static sr2hp_rec _hp_rec = { (va), SR2HP_MODULE }; \
    SR2FX_DROP_CHECK(); \
    sr2hp_frame _hp_f __attribute__((cleanup(sr2hp_leave))); \
    _hp_f.c = 0; \
    if (__builtin_expect(sr2hp_on, 1)) { \
        if (__builtin_expect(!_hp_rec.id, 0)) sr2hp_register(&_hp_rec); \
        _hp_rec.calls++; \
        sr2hp_ncalls++; \
        sr2hp_ctx *_hp_c = (sr2hp_ctx *)g_recomp_probe_ctx; \
        if (__builtin_expect(!_hp_c, 0)) _hp_c = sr2hp_new_ctx(); \
        _hp_f.c = _hp_c; \
        _hp_f.depth = _hp_c->depth; \
        if (_hp_f.depth < SR2HP_DEPTH) _hp_c->stack[_hp_f.depth] = &_hp_rec; \
        _hp_c->depth = _hp_f.depth + 1; \
        if (__builtin_expect(sr2hp_tag_on, 0)) sr2hp_tag(&_hp_rec, _hp_c, _hp_f.depth); \
        SR2HP_EDGE(_hp_c, _hp_f.depth, &_hp_rec); \
    } \
    SR2HP_ENTER_MORE()

#endif
