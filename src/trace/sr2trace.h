/* sr2trace — scenario player and state trace, shared by both sides of the
 * comparison: the hook inside the original game under Wine
 * (tests/oracle/hook/) and the recompiled build (src/app/). Same scenario
 * file, same trace file, so tests/oracle/compare.py can diff them.
 *
 * Portable C99, no platform call: guest memory is read through a callback,
 * files are plain stdio. Format: docs/testing/trace-format.md.
 *
 * The clock is the game's own step counter: frame N is the N-th call of the
 * simulation step (0x470fd0 in the eu-p3 exe), counted from 0. Everything a
 * scenario does is keyed on it, never on wall time (rules.md, oracle rules).
 */
#ifndef SR2TRACE_H
#define SR2TRACE_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SR2T_VERSION 8
#define SR2T_MAX_CMDS 4096
#define SR2T_MAX_REGIONS 32
#define SR2T_NAME 32
#define SR2T_MAX_COUNTERS 16
#define SR2T_MAX_FPSITES 64
#define SR2T_MAX_MASKS 8192        /* noise map + a scenario's own (noise.py checks) */
#define SR2T_MAX_INCLUDE 4         /* include depth */
#define SR2T_MAX_REGION 0x4000     /* bytes of one traced region */
#define SR2T_MAX_COVER 4096        /* cover sites */
#define SR2T_MAX_SUBST 64          /* substituted functions */
#define SR2T_MAX_DLLCAP 16384      /* "capture @<file>" DLL functions */

/* Reads len bytes of guest memory at addr; returns 0 on success, -1 if any
 * byte is unmapped. The original side reads the process, the recompiled side
 * its emulated address space. */
typedef int (*sr2t_read_fn)(uint32_t addr, void *dst, uint32_t len, void *user);

enum sr2t_op {
    SR2T_DOWN, SR2T_UP, SR2T_TAP, SR2T_SHOT, SR2T_DUMP, SR2T_QUIT,
    SR2T_SPEED, SR2T_TRACE, SR2T_MARK, SR2T_ALLOC
};

typedef struct {
    uint32_t frame;
    int op;
    int key;                    /* DIK scancode for DOWN/UP/TAP; ALLOC: SR2T_ALLOC_* */
    uint32_t arg;               /* TAP: frames held; SPEED: factor; DUMP: len; ALLOC: bytes */
    uint32_t addr;              /* DUMP: address, or where the pointer is (deref) */
    uint32_t off;               /* DUMP deref: offset added to the pointer */
    int deref;                  /* DUMP: 1 when written *<addr>+<off> */
    char name[SR2T_NAME];       /* SHOT, DUMP, MARK */
} sr2t_cmd;

/* One traced value per frame. kind 0: len bytes at addr. kind 1: the pointer
 * stored at addr, plus off, then len bytes there (a null pointer prints "-"). */
typedef struct {
    char name[SR2T_NAME];
    int kind;
    uint32_t addr, off, len;
} sr2t_region;

/* Bytes left out of every region they overlap (version 4): zeroed before the
 * region is hashed or printed. Written like a region, so a mask is tied to
 * memory, not to a region name: kind 0 covers [addr, addr+len); kind 1 covers
 * offsets [off, off+len) of the object whose pointer is stored at addr, in
 * every kind-1 region read through the same addr. The noise map
 * (tests/oracle/noise.py) writes them: heap pointers, values that follow the
 * hook's activity. */
typedef struct {
    int kind;
    uint32_t addr, off, len;
} sr2t_mask;

/* Call counter on a guest function: the caller increments n each time the
 * function is entered (the hook uses a breakpoint, the recompiled build its
 * function table). Printed in every trace line as name=<n>. "capture"
 * (version 8) is a counter whose first `capture` entries are also captured
 * by the caller: registers and the process's memory, for the level-2 test
 * (docs/testing/recomp-tests.md; the hook writes <outdir>/capture_<name>/). */
typedef struct {
    char name[SR2T_NAME];
    uint32_t addr;
    uint32_t n;
    uint32_t log_from, log_to;  /* logcalls: steps in which every call is logged with its caller */
    uint32_t capture;           /* capture: entries to capture (0: none) */
} sr2t_counter;

/* Floating-point study site (version 2): one instruction of a module, given
 * at the module's preferred base. Each execution is counted; its x87 (or
 * SSE) inputs and outputs are recorded by the caller in <outdir>/fp_<name>.bin
 * (docs/testing/trace-format.md) and, unless mode is LOG, the result is
 * replaced as the mode says. The caller implements all of it; sr2trace only
 * parses the directive and prints n in every trace line. */
enum sr2t_fpmode {
    SR2T_FP_LOG,                /* observe only */
    SR2T_FP_ROUND53,            /* result rounded to double (what C double gives) */
    SR2T_FP_ROUND24,            /* result rounded to float */
    SR2T_FP_ULP53,              /* result + arg ulps of a double */
    SR2T_FP_ULP24,              /* result + arg ulps of a float */
    SR2T_FP_REL,                /* result * (1 + arg) (x87 and SSE) */
    SR2T_FP_EXACT               /* SSE estimate replaced by the exact 1/x or 1/sqrt(x) in float */
};
#define SR2T_FP_ST0 1           /* which x87 outputs a mode changes */
#define SR2T_FP_ST1 2
typedef struct {
    char name[SR2T_NAME];
    char module[SR2T_NAME];     /* "exe" or a DLL file name (case-insensitive) */
    uint32_t addr;              /* at the module's preferred base */
    int mode;
    double arg;
    int outs;                   /* SR2T_FP_ST0 | SR2T_FP_ST1 (x87; default ST0) */
    int sse;                    /* 1: SSE estimate (fpsse) */
    int sse_dst;                /* destination xmm register */
    char sse_src[16];           /* "xmmN" or "<reg>+<disp>" (memory operand) */
    uint32_t n;                 /* executions */
} sr2t_fpsite;

/* A DLL function of a "capture @<file>" list (v8): "<Module.dll> 0x<addr>",
 * the address at the module's preferred base; the caller arms it where the
 * module is loaded. */
typedef struct {
    char module[SR2T_NAME];
    uint32_t pref;
} sr2t_dllcap;

typedef struct {
    sr2t_cmd cmds[SR2T_MAX_CMDS];
    int ncmds, next;
    sr2t_region regions[SR2T_MAX_REGIONS];
    int nregions;
    sr2t_mask masks[SR2T_MAX_MASKS];
    int nmasks;
    sr2t_counter counters[SR2T_MAX_COUNTERS];
    int ncounters;
    sr2t_fpsite fpsites[SR2T_MAX_FPSITES];
    int nfpsites;
    uint32_t covers[SR2T_MAX_COVER];    /* "cover <addr>" (v5): one-shot sites, sorted; the caller logs the first hit */
    int ncovers;
    uint32_t substs[SR2T_MAX_SUBST];    /* "substitute <addr>" (v6): run the lifted function instead (the hook) */
    int nsubsts;
    int subst_list;                     /* "substitute @<file>" (v7): every function the DLL was told to take */
    int cover_capture;                  /* "capture @<file>" (v8): the cover sites, read from the file, also
                                           capture their first entry (the caller, tests/emu/l2.py) */
    sr2t_dllcap dllcaps[SR2T_MAX_DLLCAP];   /* the file's "<Module.dll> 0x<addr>" lines */
    int ndllcaps;
    int fpu;                    /* "fpu": print fpcw/mxcsr (set by the caller each step) in every line */
    uint32_t fpcw, mxcsr;       /* the main thread's x87 control word and MXCSR at this step */
    int force_cw;               /* "fpcw <v>": the caller loads cw_value at the start of every step */
    uint32_t cw_value;
    uint32_t every;             /* trace every N frames (default 1) */
    uint32_t frame;             /* frames seen so far */
    uint8_t keys[256];          /* injected key state, 0x80 = down */
    uint32_t release_at[256];   /* TAP: frame at which the key goes up */
    uint32_t speed;             /* clock real: time scale requested by the scenario */
    int lockstep;               /* clock lockstep (default): one step per drawn frame */
    int quit;
    uint32_t alloc[8];          /* ALLOC: blocks the caller allocates this frame, one call each */
    int alloc_kind[8];          /* SR2T_ALLOC_*: which allocator */
    int nalloc;
    FILE *trace, *events;
    char outdir[512];
    sr2t_read_fn read;
    void *user;
} sr2t;

/* Parses a scenario (see tests/oracle/scenarios/README.md). Returns 0, or -1
 * with a message in err. */
int sr2t_load(sr2t *t, const char *path, char *err, int errlen);

/* Opens <outdir>/trace.txt and <outdir>/events.txt. target names the side
 * ("original" or "recomp") in the header. */
int sr2t_open(sr2t *t, const char *outdir, const char *target, sr2t_read_fn read, void *user);

/* Called at the start of every simulation step. Applies the commands due at
 * this frame, writes the trace line, and returns a bitmask of SR2T_ACT_* the
 * caller must perform (screenshot, quit). t->frame is then incremented. */
#define SR2T_ACT_SHOT 1
#define SR2T_ACT_QUIT 2
#define SR2T_ACT_KEYS 4         /* the key state changed this frame */
#define SR2T_ACT_ALLOC 8        /* allocate t->alloc[0..nalloc) and leak them (v4) */
#define SR2T_ALLOC_GAME 0       /* "alloc": the game's own malloc (its CRT heap) */
#define SR2T_ALLOC_PROCESS 1    /* "palloc": the process heap (HeapAlloc(GetProcessHeap())) */
#define SR2T_ALLOC_VIRTUAL 2    /* "valloc": fresh pages (VirtualAlloc) */
int sr2t_step(sr2t *t, char *shot_name, int shot_len);

void sr2t_event(sr2t *t, const char *fmt, ...);
void sr2t_close(sr2t *t);

/* Key names (RETURN, ESCAPE, UP, A...) to DIK scancodes and back. */
int sr2t_key_code(const char *name);
const char *sr2t_key_name(int dik);

uint64_t sr2t_fnv1a(const void *p, uint32_t len, uint64_t h);

#ifdef __cplusplus
}
#endif
#endif
