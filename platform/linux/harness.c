/* harness.c — the test hook's work in the native host (M3 spike): what
 * tests/oracle/hook/sr2hook.c does to the original under Wine, done here to
 * the lifted game, so that both sides of a comparison write the same trace
 * from the same scenario (rules.md #21, #30; src/trace is shared).
 *
 * - The scenario and the trace: SR2H_SCENARIO and SR2H_OUT (run.py
 *   --target recomp sets them), src/trace reading guest memory.
 * - The step: the entry of 0x470fd0 called by the frame gate 0x4287f0
 *   (nested calls from the race code are not steps); the drawn frame: the
 *   entry of 0x4280a0; the scenario's counters: the entries of their
 *   addresses (exe functions only). Seen through pcrecomp's entry probe
 *   (PCR-17, recomp_enter_watch).
 * - The clock, as the hook makes it: Wine's frequency (10 MHz) for every
 *   module; in lockstep the exe's own QueryPerformanceCounter and
 *   timeGetTime (its IAT slots, as the hook patches them) advance one tick
 *   per read and jump to frame k's start at each drawn frame.
 * - The keys: the scenario's key state is OR-ed into the keyboard buffer
 *   GetDeviceState fills (dinput.c), as the hook does. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "win32hle.h"
#include "sr2trace.h"

#define STEP_ADDR 0x470fd0u     /* scene-tree update = one simulation step */
#define GATE_FUNC 0x4287f0u     /* the frame gate: a step is its call of STEP_ADDR */
#define FRAME_ADDR 0x4280a0u    /* one drawn frame */
#define BUDGET_MUL 0x4b2354u    /* the gate's budget multiplier n (1 or 2) */
#define QPF 10000000ull         /* Wine's QueryPerformanceFrequency */

#define WATCH_BASE 0x400000u
#define WATCH_SIZE 0x240000u
uint8_t recomp_enter_watch_map[WATCH_SIZE / 8];

static sr2t T;
static int active;
static uint64_t vclock, qpc_base;
static uint32_t n_frames;

static void watch(uint32_t va)
{
    if (va - WATCH_BASE < WATCH_SIZE)
        recomp_enter_watch_map[(va - WATCH_BASE) >> 3] |= (uint8_t)(1u << ((va - WATCH_BASE) & 7));
}

static uint64_t real_ticks(void)            /* 100 ns, monotonic */
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * QPF + (uint64_t)ts.tv_nsec / 100u;
}

/* ---- the clock ---- */
static void c_QueryPerformanceFrequency(void)
{
    if (A32(0)) {
        MEM32(A32(0)) = (uint32_t)QPF;
        MEM32(A32(0) + 4) = 0;
    }
    RET(1, 1);
}
static void c_QueryPerformanceCounter(void)
{
    uint64_t v = real_ticks();
    if (A32(0)) {
        MEM32(A32(0)) = (uint32_t)v;
        MEM32(A32(0) + 4) = (uint32_t)(v >> 32);
    }
    RET(1, 1);
}
static void v_QueryPerformanceCounter(void)   /* the exe's, in lockstep */
{
    uint64_t v = ++vclock;
    if (A32(0)) {
        MEM32(A32(0)) = (uint32_t)v;
        MEM32(A32(0) + 4) = (uint32_t)(v >> 32);
    }
    RET(1, 1);
}
static void v_timeGetTime(void)
{
    RET((uint32_t)(++vclock * 1000u / QPF), 0);
}

static const win32hle_shim clock_shims[] = {
    { "QueryPerformanceFrequency", c_QueryPerformanceFrequency },
    { "QueryPerformanceCounter", c_QueryPerformanceCounter },
    { "sr2.lockstep.QueryPerformanceCounter", v_QueryPerformanceCounter },
    { "sr2.lockstep.timeGetTime", v_timeGetTime },
    { NULL, NULL },
};

/* frame k starts at virtual time k * n * budget (sr2hook.c on_frame) */
static void on_frame(void)
{
    uint32_t n = MEM32(BUDGET_MUL) ? MEM32(BUDGET_MUL) : 1;
    uint64_t start = qpc_base + (uint64_t)++n_frames * (QPF / 60) * n;
    if (start > vclock)
        vclock = start;
}

/* the exe's IAT slot of dll!func, in guest memory */
static uint32_t iat_slot(const char *dll, const char *func)
{
    uint32_t base = WATCH_BASE, nt = base + MEM32(base + 0x3c), imp = MEM32(nt + 0x80);
    for (uint32_t d = base + imp; imp && MEM32(d + 12); d += 20) {
        if (strcasecmp((const char *)hle_ptr(base + MEM32(d + 12)), dll))
            continue;
        uint32_t names = base + (MEM32(d) ? MEM32(d) : MEM32(d + 16)), slots = base + MEM32(d + 16);
        for (; MEM32(names); names += 4, slots += 4)
            if (!(MEM32(names) & 0x80000000u) && !strcmp((const char *)hle_ptr(base + MEM32(names) + 2), func))
                return slots;
    }
    return 0;
}

/* ---- memory, for src/trace ---- */
static int read_guest(uint32_t addr, void *dst, uint32_t len, void *user)
{
    (void)user;
    if (!addr || (uint64_t)addr + len > 0xFFFFFFFFull)
        return -1;
    memcpy(dst, hle_ptr(addr), len);
    return 0;
}

/* ---- the probe ---- */
static void on_step(void)
{
    char shot[SR2T_NAME];
    int act = sr2t_step(&T, shot, sizeof shot);
    if (act & SR2T_ACT_SHOT)
        sr2t_event(&T, "shot %s: no picture (the dx6 facade draws nothing)", shot);
    if (act & SR2T_ACT_QUIT) {
        sr2t_close(&T);
        fflush(NULL);
        _exit(0);
    }
}

void recomp_enter_watch(uint32_t va, uint32_t caller)
{
    if (!active)
        return;
    if (va == STEP_ADDR && caller == GATE_FUNC)
        on_step();
    if (va == FRAME_ADDR && T.lockstep)
        on_frame();
    for (int i = 0; i < T.ncounters; i++)
        if (T.counters[i].addr == va) {
            sr2t_counter *c = &T.counters[i];
            c->n++;
            if (T.frame >= c->log_from && T.frame <= c->log_to)
                sr2t_event(&T, "call %s from 0x%08x", c->name, caller);
        }
}

/* the scenario's key state, for dinput.c's GetDeviceState */
const uint8_t *sr2_harness_keys(void)
{
    return active ? T.keys : NULL;
}

/* before recomp_host_init (the clock's names win over win32hle's) */
void sr2_harness_register(void)
{
    win32hle_register(clock_shims);
}

/* after the exe is mapped and bound */
void sr2_harness_start(void)
{
    const char *scen = getenv("SR2H_SCENARIO"), *out = getenv("SR2H_OUT");
    char err[256];
    if (!scen || !out)
        return;
    if (sr2t_load(&T, scen, err, sizeof err)) {
        fprintf(stderr, "[harness] %s: %s\n", scen, err);
        exit(3);
    }
    if (sr2t_open(&T, out, "recomp", read_guest, NULL)) {
        fprintf(stderr, "[harness] cannot write %s\n", out);
        exit(3);
    }
    watch(STEP_ADDR);
    watch(FRAME_ADDR);
    for (int i = 0; i < T.ncounters; i++)
        watch(T.counters[i].addr);
    if (T.lockstep) {
        uint32_t q = iat_slot("KERNEL32.dll", "QueryPerformanceCounter"), t = iat_slot("WINMM.dll", "timeGetTime");
        if (q)
            MEM32(q) = hle_resolve("sr2.lockstep.QueryPerformanceCounter");
        if (t)
            MEM32(t) = hle_resolve("sr2.lockstep.timeGetTime");
        qpc_base = vclock = real_ticks();
    }
    sr2t_event(&T, "native harness: scenario %s, %d commands, %d regions, %d counters, clock %s",
               scen, T.ncmds, T.nregions, T.ncounters, T.lockstep ? "lockstep" : "real");
    active = 1;
}
