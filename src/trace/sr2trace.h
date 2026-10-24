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

#define SR2T_VERSION 1
#define SR2T_MAX_CMDS 4096
#define SR2T_MAX_REGIONS 32
#define SR2T_NAME 32
#define SR2T_MAX_COUNTERS 16

/* Reads len bytes of guest memory at addr; returns 0 on success, -1 if any
 * byte is unmapped. The original side reads the process, the recompiled side
 * its emulated address space. */
typedef int (*sr2t_read_fn)(uint32_t addr, void *dst, uint32_t len, void *user);

enum sr2t_op {
    SR2T_DOWN, SR2T_UP, SR2T_TAP, SR2T_SHOT, SR2T_DUMP, SR2T_QUIT,
    SR2T_SPEED, SR2T_TRACE, SR2T_MARK
};

typedef struct {
    uint32_t frame;
    int op;
    int key;                    /* DIK scancode for DOWN/UP/TAP */
    uint32_t arg;               /* TAP: frames held; SPEED: factor; DUMP: len */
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

/* Call counter on a guest function: the caller increments n each time the
 * function is entered (the hook uses a breakpoint, the recompiled build its
 * function table). Printed in every trace line as name=<n>. */
typedef struct {
    char name[SR2T_NAME];
    uint32_t addr;
    uint32_t n;
    uint32_t log_from, log_to;  /* logcalls: steps in which every call is logged with its caller */
} sr2t_counter;

typedef struct {
    sr2t_cmd cmds[SR2T_MAX_CMDS];
    int ncmds, next;
    sr2t_region regions[SR2T_MAX_REGIONS];
    int nregions;
    sr2t_counter counters[SR2T_MAX_COUNTERS];
    int ncounters;
    uint32_t every;             /* trace every N frames (default 1) */
    uint32_t frame;             /* frames seen so far */
    uint8_t keys[256];          /* injected key state, 0x80 = down */
    uint32_t release_at[256];   /* TAP: frame at which the key goes up */
    uint32_t speed;             /* clock real: time scale requested by the scenario */
    int lockstep;               /* clock lockstep (default): one step per drawn frame */
    int quit;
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
