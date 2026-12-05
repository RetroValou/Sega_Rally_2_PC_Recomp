/* hotprobe.h — the per-function probes of the lift (study/vita-optimisation.md
 * A1/A3): forced into every lifted file of a probe build (-include), through
 * pcrecomp's RECOMP_ENTER_EXTRA and RECOMP_ICALL_PROBE (PCR-30). No normal build
 * sees it.
 *
 * SR2_HOTPROBE (scripts/build_hotprobe.py, build_vita.py --hotprobe): where the
 * time goes. Every lifted function keeps a counter and a shadow call stack; a
 * thread samples that stack (hotprobe.c), so a report gives each function's own
 * time, its time with its callees, and the time in each import. */
#ifndef SR2_HOTPROBE_H
#define SR2_HOTPROBE_H
#include <stdint.h>

#ifndef SR2HP_MODULE
#define SR2HP_MODULE "?"
#endif

#define SR2HP_DEPTH 1024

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
} sr2hp_ctx;

typedef struct {
    sr2hp_ctx *c;
    uint32_t depth;
} sr2hp_frame;

extern void *g_recomp_probe_ctx;        /* host_lite.c (PCR-30) */
void sr2hp_register(sr2hp_rec *r);
sr2hp_ctx *sr2hp_new_ctx(void);
extern volatile int sr2hp_tag_on;       /* SR2HP_TAG's step range is running (hotprobe.c) */
void sr2hp_tag(sr2hp_rec *r, sr2hp_ctx *c, uint32_t depth);
void sr2hp_start(void);                 /* the sampling thread (sampler.c's entry calls it) */
void sr2hp_dump(void);                  /* the files, now (harness.c, before its _exit) */

/* the probe on (options.txt / SR2_OPT_ `hp_mode`, hotprobe.c): when off, a function's entry and return
 * cost a test each and nothing is counted (the run's real times, in the same binary) */
extern volatile int sr2hp_on;
extern uint32_t sr2hp_ncalls;           /* every probed call (and native entry) while on: hotprobe.c's frame counts */
static inline __attribute__((always_inline)) void sr2hp_leave(sr2hp_frame *f)
{
    if (f->c)
        f->c->depth = f->depth;
}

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
    }

#endif
