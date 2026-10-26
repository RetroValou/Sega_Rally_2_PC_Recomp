/* sr2hook.h — what the parts of the test hook share (sr2hook.c: steps,
 * clock, keys, shots, DirectInput; sr2hook_fp.c: the floating-point study). */
#ifndef SR2HOOK_H
#define SR2HOOK_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../src/trace/sr2trace.h"

/* int3 sites: [0] the step (the scenario clock), [1] the frame start
 * (lockstep clock), then the scenario's call counters, the step's return
 * addresses (FP phase), and the FP sites (armed with their module). */
typedef struct {
    volatile uint8_t *at;
    uint8_t byte;
    sr2t_counter *counter;
    sr2t_fpsite *fp;            /* floating-point site (armed with its module) */
    int stepend;                /* return address of a gate call of the step: the step is over */
    HMODULE mod;
    int armed;
    FILE *rec;
    uint32_t recorded;
} site;

/* A breakpoint puts the displaced byte back for one single-stepped
 * instruction; the re-arm is kept per thread, with what an FP site needs
 * from before the instruction. */
typedef struct {
    DWORD tid;
    site *s;
    uint8_t st[2][10];          /* x87 ST0, ST1 before */
    uint8_t xin[16];            /* SSE source before */
    uint16_t cw;
    uint32_t mxcsr;
} pending;

extern sr2t T;
extern char outdir[MAX_PATH];
extern site sites[];
extern int nsites, nfixed;      /* sites [0, nfixed) are armed once, at install */
extern pending pend[64];
extern volatile int in_step;    /* inside a simulation step (FP phase tagging) */
extern DWORD main_tid;

int read_mem(uint32_t addr, void *dst, uint32_t len, void *user);
void poke(volatile uint8_t *at, uint8_t v);

/* sr2hook_fp.c */
void fp_on_step(CONTEXT *c);            /* control word, MXCSR, thread samples, at a step's start */
void fp_force_cw(CONTEXT *c);           /* "fpcw": load the scenario's control word */
void fp_before(CONTEXT *c, site *s, pending *pd);
void fp_after(CONTEXT *c, pending *pd, int slot);
void fp_arm_sites(void);                /* arm the FP sites whose module is loaded */
void fp_disarm_module(HMODULE h);       /* before the exe frees a DLL */
void fp_report(void);                   /* at quit: modules seen on stacks, counts per site */

/* sr2hook_capture.c */
void capture_at(const char *name, uint32_t k, CONTEXT *ctx);  /* "capture": registers and memory at an entry */
void capture_module_loaded(const char *name, HMODULE h);       /* arm the list's DLL functions there */
void capture_module_unloaded(HMODULE h, uint32_t size);
int capture_dll_hit(uint32_t addr, CONTEXT *ctx);              /* a DLL function's first entry: captured */
extern uint8_t cover_byte[];            /* sr2hook.c: what each cover site displaces */
#endif
