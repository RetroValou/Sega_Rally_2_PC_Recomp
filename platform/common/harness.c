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
 *   per read and jump to frame k's start at each drawn frame; its
 *   GetTickCount starts at GTC_LOCKSTEP_BASE and advances a millisecond per
 *   read (question #22).
 * - The keys: the scenario's key state is OR-ed into the keyboard buffer
 *   GetDeviceState fills (dinput.c), as the hook does.
 * - The bench (SR2H_BENCH=1, the PS Vita's bench mode, platform/vita/measure/bench.c):
 *   each drawn frame timed in three parts, <out>/bench.csv; SR2H_SHOTS=0
 *   skips the screenshots (nobody grabs the display there). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>
#include "win32hle.h"
#include "hal.h"
#include "sr2trace.h"
#include "work.h"
#ifdef SR2_HOTPROBE
void sr2hp_dump(void);                  /* hotprobe.c */
void sr2hp_frame_end(uint32_t us);      /* hotprobe.c: the slow frames' profile */
void sr2hp_frame_calls(uint32_t step);  /* hotprobe.c: each frame's calls (SR2HP_CALLS) */
void sr2hp_frame_info(int *on, uint32_t *calls);   /* hotprobe.c: hp_mode 3's frame: the probe on, its calls */
void sr2hp_frame_flip(uint32_t us, int on, uint32_t calls);
void sr2hp_draw_frame(uint32_t step, uint32_t us);   /* hotprobe.c: draws by function by slices of frames */
#endif
#ifdef SR2_HOTPROBE
#define HP_COLS ",hp,hp_calls"                  /* hp_mode 3: the probe on in this frame, its calls */
#else
#define HP_COLS ""
#endif
/* prof.c's count of the diagnostics' own writes (absent without PROF=1) */
extern volatile uint32_t sr2_prof_writes __attribute__((weak));

extern void (*dx6_now)(uint32_t *step, uint32_t *frame);   /* src/dx6/dxrec.c */
void dxrec_flush(void);

#define STEP_ADDR 0x470fd0u     /* scene-tree update = one simulation step */
#define GATE_FUNC 0x4287f0u     /* the frame gate: a step is its call of STEP_ADDR */
#define FRAME_ADDR 0x4280a0u    /* one drawn frame */
#define DRAW_ADDR 0x63b9f5u     /* the frame's drawing walk, called by FRAME_ADDR after the gate */
#define BUDGET_MUL 0x4b2354u    /* the gate's budget multiplier n (1 or 2) */
#define QPF 10000000ull         /* Wine's QueryPerformanceFrequency */
#define GTC_LOCKSTEP_BASE 1000000u      /* GetTickCount's start in lockstep (ms): sr2hook.c too */

#define WATCH_BASE 0x400000u
#define WATCH_SIZE 0x240000u
uint8_t recomp_enter_watch_map[WATCH_SIZE / 8];

static sr2t T;
static int active;
static uint64_t vclock, qpc_base;
static uint32_t gtc_reads;
static uint32_t n_frames;
static uint32_t game_tid, real_getproc;     /* the thread that steps; the exe's GetProcAddress */
static int shots = 1;
void (*sr2_harness_quit_hook)(void);        /* the platform's last word before the scenario's quit */
void sr2_autosave_register(void);           /* autosave.c */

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
/* The frame gate 0x4287f0 waits for its 1/60 s by reading the clock in a
 * loop (0x4288f0: 0x4287a0 reads QueryPerformanceCounter, until now - last
 * > steps * budget: docs/game/runtime.md), which keeps core 0 at 100 % in
 * the menus. A read from 0x4287a0 sleeps instead until 0.5 ms before that
 * deadline, the machine given up, then answers the real clock: the game sees
 * the times it would have seen spinning, a few fewer reads. The gate's
 * object is ecx there (registers are written out before an import), its last
 * time [+0x1c] and budget [+0x24] in QPF ticks, the steps of this frame ebx
 * (the gate's, 1 to 5). Not in lockstep: the exe reads the virtual clock.
 *
 * Never on a frame's first read (a new [+0x1c]): in a race that read is the
 * catch-up test (0x42889e), and a sleep there that overshot the deadline
 * would itself cost a catch-up step. The spin's reads follow.
 *
 * The catch-up, options.txt `catchup`: 2 smooth, 1 the game's, 0 held.
 * When a frame took more than its budget, the game's gate runs up to 4 extra
 * steps without drawing (0x4288a6: elapsed > steps * budget) and then waits for
 * the end of the next 1/60 s, so a frame a little late is shown for two.
 * 2 (the default where the gate is in C, SR2_GATE: src/hle/exe/gate.c): the
 * frames' ends kept on the 60 Hz line, a lateness under one step carried as a
 * debt (sr2_gate_debt) that the next frames repay by waiting less (the sleep
 * below aims at the gate's own deadline, the debt taken off), a catch-up step
 * only when it reaches a whole step. 1: the game's gate as it is. 0: a frame
 * whose first read is late gets exactly its deadline: the test fails, and the
 * spin's next read is past it. The time lost is taken out of the clock the game
 * reads (clk_off), so the game slows down with the machine instead of skipping
 * drawn frames: every step is drawn. Each changes which steps are drawn (pacing
 * is state: docs/game/runtime.md); lockstep reads its own clock and the gate
 * keeps the game's pacing there (sr2_gate_pacing stays 1).
 *
 * SR2_PACE_SIM=work:spike:pct:step (ms, ms, percent, ms; a test only): a
 * machine of the PS Vita's speed on a fast PC, each frame's work slept at its
 * first read of the clock (work, plus spike in pct % of the frames) and each
 * catch-up step's (step), so the pacings can be compared here (the gate's
 * report at the exit: frames by steps and by the time between two ends). */
#define GATE_CLOCK_READ 0x004287A0u
#ifdef __vita__
#define CATCHUP_DEF 0
#else
#define CATCHUP_DEF 1
#endif
/* the default where the gate is in C: smooth in the release (and Linux), none in the measuring
 * builds (owner, 2026-11-13: the diagnostics, bench and hot-probe apps measure every step drawn) */
#if defined(SR2_PROF) || defined(SR2_HOTPROBE) || defined(SR2_BENCH)
#define CATCHUP_GATE_DEF 0
#elif defined(SR2_CORRECTED)    /* --corrected (owner, 2026-11-15): the smooth pacing, the most frames drawn */
#define CATCHUP_GATE_DEF 2
#else                           /* the original's catch-up */
#define CATCHUP_GATE_DEF 1
#endif
/* the gate in C (src/hle/exe/gate.c, SR2_GATE builds), absent otherwise */
extern int sr2_gate_pacing __attribute__((weak));
extern uint32_t sr2_gate_debt __attribute__((weak));
extern uint32_t sr2_gate_steps[6] __attribute__((weak));
extern uint32_t sr2_gate_gap[3] __attribute__((weak));
static uint64_t clk_off;                /* ticks taken out of the real clock */
static unsigned gate_frames, late_frames;
static int catchup = -1;
static void catchup_report(void)
{
    static const char *const name[] = { "held", "the game's", "smooth" };
    if (gate_frames)
        fprintf(stderr, "[harness] gate: %u frames, %u late at the catch-up test (%s), %.1f s taken out of the clock\n",
                gate_frames, late_frames, name[catchup < 0 ? 1 : catchup], (double)clk_off / QPF);
    if (&sr2_gate_steps && &sr2_gate_gap && sr2_gate_gap[0] + sr2_gate_gap[1] + sr2_gate_gap[2])
        fprintf(stderr, "[harness] gate in C: frames of 1/2/3/4/5 steps %u/%u/%u/%u/%u; ends apart <= 1.1 step %u, <= 2.1 %u, more %u\n",
                sr2_gate_steps[1], sr2_gate_steps[2], sr2_gate_steps[3], sr2_gate_steps[4], sr2_gate_steps[5],
                sr2_gate_gap[0], sr2_gate_gap[1], sr2_gate_gap[2]);
}
/* SR2_PACE_SIM: the work of a slower machine slept (a test of the pacings) */
static struct { uint32_t work, spike, pct, step; } sim;
static void sim_sleep(uint32_t us)
{
    uint64_t end = real_ticks() + (uint64_t)us * (QPF / 1000000);
    hle_block_begin();
    if (us > 200)
        usleep(us - 200);
    while (real_ticks() < end)
        ;
    hle_block_end();
}
static uint64_t game_clock(void)
{
    static int spin = -1;               /* SR2_GATE_SPIN=1: the game's own spin, for a comparison */
    static uint32_t frame = 1;          /* the last time of the frame whose first read was seen */
    static uint32_t sim_ebx;            /* SR2_PACE_SIM: the steps already slept for in this frame */
    if (spin < 0) {
        spin = getenv("SR2_GATE_SPIN") && atoi(getenv("SR2_GATE_SPIN")) != 0;
        catchup = hal_option("catchup", &sr2_gate_pacing ? CATCHUP_GATE_DEF : CATCHUP_DEF);
        if (catchup < 0 || catchup > 2 || (catchup == 2 && !&sr2_gate_pacing))
            catchup = 1;
        if (&sr2_gate_pacing)           /* lockstep keeps the game's pacing (sr2_harness_start too) */
            sr2_gate_pacing = catchup == 2 && !(active && T.lockstep) ? 2 : 1;
        fprintf(stderr, "[harness] catch-up: %s\n", catchup == 2 ? "smooth (the frames' ends on the 60 Hz line, a debt repaid)"
                : catchup ? "the game's" : "off: a late frame slows the game instead of skipping draws");
        const char *ps = getenv("SR2_PACE_SIM");
        if (ps && sscanf(ps, "%u:%u:%u:%u", &sim.work, &sim.spike, &sim.pct, &sim.step) == 4) {
            sim.work *= 1000, sim.spike *= 1000, sim.step *= 1000;
            fprintf(stderr, "[harness] SR2_PACE_SIM: frame %u us, +%u us in %u %%, catch-up step %u us\n",
                    sim.work, sim.spike, sim.pct, sim.step);
        }
    }
    uint64_t now = real_ticks() - clk_off;
    if (g_cur_func != GATE_CLOCK_READ || !g_ecx || g_ebx < 1 || g_ebx > 5)
        return now;
    uint32_t last = MEM32(g_ecx + 0x1c), budget = MEM32(g_ecx + 0x24);
    if (!budget || budget > QPF / 10)
        return now;
    if (sim.work | sim.step) {
        uint32_t us = 0;
        if (frame != last) {
            sim_ebx = g_ebx;
            us = sim.work + ((uint32_t)rand() % 100u < sim.pct ? sim.spike : 0);
        } else if (g_ebx > sim_ebx) {
            us = (g_ebx - sim_ebx) * sim.step;
            sim_ebx = g_ebx;
        }
        if (us) {
            sim_sleep(us);
            now = real_ticks() - clk_off;
        }
    }
    uint32_t elapsed = (uint32_t)now - last, target = g_ebx * budget;
    if (catchup == 2 && &sr2_gate_debt)     /* the gate's own deadline: its debt repaid */
        target -= sr2_gate_debt < target ? sr2_gate_debt : target;
    if (frame != last) {                /* the frame's first read */
        frame = last;
        gate_frames++;
#ifdef SR2_HOTPROBE
        sr2hp_frame_end(elapsed / (QPF / 1000000));    /* since the gate let the last one go: its work */
#endif
        if (elapsed <= target)
            return now;
        late_frames++;
        if (catchup)
            return now;
        clk_off += elapsed - target;
        return now - (elapsed - target);
    }
    if (spin || elapsed >= target || target - elapsed <= QPF / 2000)
        return now;
    uint32_t us = (target - elapsed - QPF / 2000) / (QPF / 1000000);   /* to 0.5 ms before */
    hle_block_begin();
    usleep(us);
    hle_block_end();
    return real_ticks() - clk_off;
}
static void c_QueryPerformanceCounter(void)
{
    uint64_t v = game_clock();
    if (A32(0)) {
        MEM32(A32(0)) = (uint32_t)v;
        MEM32(A32(0) + 4) = (uint32_t)(v >> 32);
    }
    RET(1, 1);
}
/* Lockstep: the gate's spin on the clock (src/hle/exe/gate.c) jumped to its end. Each read of the
 * exe's clock adds one tick (v_QueryPerformanceCounter), so a wait for n more ticks was n reads:
 * after a catch-up step the gate waits one more budget, 166 666 reads, ~120 ms on the PS Vita (the
 * bench's 2-step frames, 2026-11-24). Adding n at once gives the read that ends the spin the
 * value it had. 1 done; 0 not lockstep (the caller spins as before). */
int sr2_harness_clock_skip(uint32_t n)
{
    if (!active || !T.lockstep)
        return 0;
    vclock += n;
    return 1;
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
static void v_GetTickCount(void)
{
    RET(GTC_LOCKSTEP_BASE + ++gtc_reads, 0);
}
/* The target's loadhold patch holds a stage's loading screen until
 * GetTickCount has moved 3 s, sleeping 10 ms between looks; it finds Sleep
 * through the exe's GetProcAddress. In lockstep GetTickCount moves a
 * millisecond per read, so a hold was ~3 000 real sleeps (~30 s). On the
 * game's thread that Sleep yields instead: the same reads, the same values,
 * no wait (sr2hook.c does the same under Wine). */
static void v_Sleep(void)                   /* (ms) */
{
    uint32_t ms = game_tid && hle_thread_id() == game_tid ? 0 : A32(0);
    hle_block_begin();
    if (ms)
        usleep(ms * 1000u);
    else
        sched_yield();
    hle_block_end();
    RET(0, 1);
}
static void v_GetProcAddress(void)          /* (module, name or ordinal) */
{
    uint32_t a[2] = { A32(0), A32(1) };
    if (a[1] >= 0x10000u && !strcmp((const char *)hle_ptr(a[1]), "Sleep"))
        RET(hle_resolve("sr2.lockstep.Sleep"), 2);
    RET(hle_call_guest(real_getproc, 2, a), 2);
}

static const win32hle_shim clock_shims[] = {
    { "QueryPerformanceFrequency", c_QueryPerformanceFrequency },
    { "QueryPerformanceCounter", c_QueryPerformanceCounter },
    { "sr2.lockstep.QueryPerformanceCounter", v_QueryPerformanceCounter },
    { "sr2.lockstep.timeGetTime", v_timeGetTime },
    { "sr2.lockstep.GetTickCount", v_GetTickCount },
    { "sr2.lockstep.Sleep", v_Sleep },
    { "sr2.lockstep.GetProcAddress", v_GetProcAddress },
    { NULL, NULL },
};

/* ---- the bench: where a drawn frame's wall-clock time goes, per frame ----
 * pre  : the frame's entry to the gate's step (input update, 0x428000)
 * gate : the step's entry to the drawing walk (the step, the Present, the
 *        gate's spin: in lockstep one step and a read or two of the clock)
 * draw : the drawing walk to the next frame's entry (the walk, the HUD, the
 *        end of the frame, the message pump)
 * wait : of the three, the time the game waited for the render thread
 *        (platform/gl/gfx_thread.c), so a GPU-bound frame shows as such.
 * harness: the harness's own work in the frame (the trace's line, the
 *        scenario's commands), taken out of gate; the bench line's own write
 *        falls between two frames and is in none. The trace, the events and
 *        the CSV get 1 MB buffers: a memory card's write blocks the game. 
 * One line per frame in <out>/bench.csv (microseconds), a summary in
 * <out>/bench.txt at the quit and every 600 frames in the log. */
extern volatile uint64_t sr2_render_wait_us;    /* platform/gl/gfx_thread.c */
static FILE *bench_csv;
extern uint32_t d3d_idle_us;            /* src/dx6/d3d.c */
static uint64_t b_frame, b_step, b_draw, b_wait, b_harness;
static uint64_t b_sum[5], b_win[5];
static uint32_t b_n, b_wn;

static uint64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

#ifdef SR2_WORK
uint32_t sr2_work[WK_COUNT];                    /* src/hal/work.h: one frame's work, a line of bench.csv */
volatile uint32_t sr2_work_r[WR_COUNT];         /* work.h: the render thread's, cumulative (r_* columns) */
static uint32_t work_r_seen[WR_COUNT];          /* their values at the line before */
uint32_t sr2_work_lap_n, sr2_work_lap_on;        /* work.h WORK_T0V: the calls, one in four timed */
uint32_t sr2_work_laps;                          /* work.h: options.txt work_laps=1, set with bench.csv */
uint32_t sr2_work_clk_ns;                        /* one clock read, taken off each lap (work.h) */
volatile uint8_t sr2_phase;                      /* work.h PHASE: the game thread's, sampled by sampler.c */
static uint64_t work_clock(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}
/* the clock is a system call on the PS Vita (~1.2 us): a lap held one read of it, times four
 * when sampled, ~0.33 ms a frame a lap at ~270 draws (run26). Its cost measured once (the mean
 * of 2 000 reads in a row) and taken off each lap. */
uint64_t sr2_work_ns(void)
{
    static int calibrated;
    if (!calibrated) {
        calibrated = 1;
        const uint64_t t0 = work_clock();
        for (int i = 0; i < 2000; i++)
            (void)work_clock();
        sr2_work_clk_ns = (uint32_t)((work_clock() - t0) / 2001);
        fprintf(stderr, "[bench] a clock read costs %u ns: taken off each work lap\n", sr2_work_clk_ns);
    }
    return work_clock();
}
#endif

static void bench_line(FILE *f, const char *what, const uint64_t *s, uint32_t n)
{
    if (!n)
        return;
    fprintf(f, "%s frames %u | ms per frame: pre %.3f gate %.3f draw %.3f total %.3f | render wait %.3f | harness %.3f\n",
            what, n, s[0] / 1e3 / n, s[1] / 1e3 / n, s[2] / 1e3 / n, (s[0] + s[1] + s[2]) / 1e3 / n, s[3] / 1e3 / n,
            s[4] / 1e3 / n);
}

static void bench_frame(void)                  /* at a frame's entry: the frame before is complete */
{
    uint64_t t = now_us(), w = sr2_render_wait_us;
    /* diag: a diagnostic wrote during the frame ([prof] report, [freeze]
     * line, a CSV): its time is in the frame, a slow frame of the probe's own */
    static uint32_t writes_seen;
    const uint32_t writes = &sr2_prof_writes ? sr2_prof_writes : 0;
    const int diag = writes != writes_seen;
    writes_seen = writes;
    if (b_frame && b_step > b_frame && b_draw > b_step) {
        uint64_t gate = b_draw - b_step, h = b_harness < gate ? b_harness : gate;
        uint64_t v[5] = { b_step - b_frame, gate - h, t - b_draw, w - b_wait, h };
        fprintf(bench_csv, "%u,%u,%llu,%llu,%llu,%llu,%llu,%d", n_frames - 1, T.frame, (unsigned long long)v[0],
                (unsigned long long)v[1], (unsigned long long)v[2], (unsigned long long)v[3], (unsigned long long)v[4], diag);
#ifdef SR2_WORK
        for (int i = 0; i < WK_COUNT; i++)
            fprintf(bench_csv, ",%u", sr2_work[i]);
        for (int i = 0; i < WR_COUNT; i++) {    /* the render thread's increase since the line before */
            const uint32_t r = sr2_work_r[i];
            fprintf(bench_csv, ",%u", r - work_r_seen[i]);
            work_r_seen[i] = r;
        }
#endif
#ifdef SR2_HOTPROBE
        int hp_on;
        uint32_t hp_calls;
        sr2hp_frame_info(&hp_on, &hp_calls);
        fprintf(bench_csv, ",%d,%u", hp_on, hp_calls);
#endif
        fputc('\n', bench_csv);
        for (int i = 0; i < 5; i++)
            b_sum[i] += v[i], b_win[i] += v[i];
#ifdef SR2_HOTPROBE
        sr2hp_frame_end((uint32_t)(v[0] + v[1] + v[2]));   /* the frame's own work, the harness's apart */
        sr2hp_frame_flip((uint32_t)(v[0] + v[1] + v[2]), hp_on, hp_calls);
        sr2hp_frame_calls(T.frame);
        sr2hp_draw_frame(T.frame, (uint32_t)(v[0] + v[1] + v[2]));
#endif
        b_n++;
        if (++b_wn == 600) {
            char what[64];
            snprintf(what, sizeof what, "[bench] step %u:", T.frame);
            bench_line(stderr, what, b_win, b_wn);
            memset(b_win, 0, sizeof b_win);
            b_wn = 0;
        }
    }
#ifdef SR2_WORK
    memset(sr2_work, 0, sizeof sr2_work);   /* the next frame's */
#endif
    b_frame = now_us();                     /* the line's own write is in no part */
    b_step = b_draw = b_harness = 0;
    b_wait = w;
}

static void bench_close(void)
{
    char path[600];
    FILE *f;
    if (!bench_csv)
        return;
    fclose(bench_csv);
    bench_csv = NULL;
    snprintf(path, sizeof path, "%s/bench.txt", T.outdir);
    if ((f = fopen(path, "w"))) {
        bench_line(f, "whole run:", b_sum, b_n);
        fclose(f);
    }
    bench_line(stderr, "[bench] whole run:", b_sum, b_n);
}

/* Each drawn frame starts one budget after the last clock read of the one
 * before (sr2hook.c on_frame): the gate then sees just under a budget gone
 * and its spin ends after a read or two. Frames used to start at k * budget
 * from the run's start: the gate ends a frame strictly past a budget after
 * its last read, so each frame drifted two ticks later and the spin grew by
 * two reads a frame, quadratic in the run's length (18 500 reads
 * a frame at the end of a CAR demo; attract ~500 million under Wine). */
static void on_frame(void)
{
    uint32_t n = MEM32(BUDGET_MUL) ? MEM32(BUDGET_MUL) : 1;
    n_frames++;
    vclock += (QPF / 60) * n - 1;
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

/* ---- the keys as window messages (sr2hook.c post_keys): the exe's own
 * text and lobby screens read WM_KEYDOWN; SR2H_WMKEYS=0 turns it off ---- */
#define HWND_ADDR 0x5088acu     /* the game window */
#define WM_KEYDOWN 0x100u
#define WM_KEYUP 0x101u
static int wmkeys = 1;
static uint8_t prev_keys[256];

/* DIK (set 1) -> virtual key, as MapVirtualKeyA(.., MAPVK_VSC_TO_VK) gives
 * them on a US layout, the extended keys as the hook names them */
static uint32_t dik_to_vk(int dik, int *ext)
{
    static const uint8_t VK[0x59] = {
        0, 0x1b, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0xbd, 0xbb, 0x08, 0x09,
        'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 0xdb, 0xdd, 0x0d, 0x11, 'A', 'S',
        'D', 'F', 'G', 'H', 'J', 'K', 'L', 0xba, 0xde, 0xc0, 0x10, 0xdc, 'Z', 'X', 'C', 'V',
        'B', 'N', 'M', 0xbc, 0xbe, 0xbf, 0x10, 0x6a, 0x12, 0x20, 0x14, 0x70, 0x71, 0x72, 0x73, 0x74,
        0x75, 0x76, 0x77, 0x78, 0x79, 0x90, 0x91, 0x24, 0x26, 0x21, 0x6d, 0x25, 0x0c, 0x27, 0x6b, 0x23,
        0x28, 0x22, 0x2d, 0x2e, 0, 0, 0xe2, 0x7a, 0x7b,
    };
    *ext = (dik & 0x80) != 0;
    switch (dik) {
    case 0xc8: return 0x26;     /* VK_UP */
    case 0xd0: return 0x28;     /* VK_DOWN */
    case 0xcb: return 0x25;     /* VK_LEFT */
    case 0xcd: return 0x27;     /* VK_RIGHT */
    case 0x9c: return 0x0d;     /* VK_RETURN */
    case 0x9d: return 0xa3;     /* VK_RCONTROL */
    }
    return (dik & 0x7f) < (int)sizeof VK ? VK[dik & 0x7f] : 0;
}

static void post_keys(const uint8_t *keys)
{
    uint32_t hwnd = MEM32(HWND_ADDR);
    for (int k = 0; k < 256; k++) {
        int ext;
        uint32_t vk, lp;
        if (keys[k] == prev_keys[k])
            continue;
        prev_keys[k] = keys[k];
        if (!wmkeys || !hwnd || !(vk = dik_to_vk(k, &ext)))
            continue;
        lp = 1u | (uint32_t)(k & 0x7f) << 16 | (uint32_t)ext << 24;
        if (keys[k])
            hle_post_message(hwnd, WM_KEYDOWN, vk, lp);
        else
            hle_post_message(hwnd, WM_KEYUP, vk, lp | 1u << 30 | 1u << 31);
    }
}

/* Recording (SR2H_RECORD, run.py --record NAME --target recomp; owner 2026-11-15: the game
 * under Wine crawled on the PC even in hardware GL): the player plays the native build in its
 * window; their keys, sampled once per step (the game sees that sample, as with the hook's
 * recorder), are written as « <step> down|up 0x<dik> » lines when they change, the hook's
 * format, to the card or disk at each change of screen and at the end (a quit, the game's
 * EXIT; owner 2026-11-15: not at each change, not on a timer); each step then waits for its 1/60 s of real time (lockstep stays: the replay's
 * steps are the recording's). The PS Vita's audit build (AUDIT=1, platform/vita/measure/record.c)
 * records too, its pad given as keys. */
static FILE *rec_f;
static uint8_t rec_live[256], rec_cur[256];
static uint32_t rec_step_frames;                /* n_frames at the last step: a pause makes frames without steps */
static uint64_t rec_next_ns;
static int rec_fast;
/* at each change of screen too (the save's hook, modules.c; owner 2026-11-15): a console
 * closed from the LiveArea loses the keys since the last screen; the game's own EXIT goes
 * through on_exit_process */
static void (*rec_prev_screen_hook)(void);
static void rec_screen(void)
{
    if (rec_f)
        fflush(rec_f);
    if (rec_prev_screen_hook)
        rec_prev_screen_hook();
}
void sr2_harness_live_keys(const uint8_t *keys)
{
    if (rec_f)
        memcpy(rec_live, keys, 256);
}
static uint64_t rec_now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
static void record_step(void)
{
    rec_step_frames = n_frames;
    for (int k = 0; k < 256; k++) {
        const uint8_t v = (rec_live[k] | T.keys[k]) ? 0x80 : 0;
        if (v != rec_cur[k]) {
            fprintf(rec_f, "%u %s 0x%02x\n", T.frame - 1, v ? "down" : "up", k);
        }
        rec_cur[k] = v;
    }
    if (rec_fast)
        return;
    uint64_t now = rec_now_ns();
    if (!rec_next_ns || now > rec_next_ns + 1000000000u)
        rec_next_ns = now;                      /* first step, or after a pause: no catching up */
    rec_next_ns += 1000000000u / 60;
    while ((now = rec_now_ns()) < rec_next_ns) {
        const uint64_t d = rec_next_ns - now;
        if (d > 1000000)
            usleep((unsigned)((d - 500000) / 1000));
        else
            sched_yield();
    }
}

/* played, no scenario (hal_keyboard, the machine held): the player's keys reach
 * the same window messages */
void sr2_harness_play_keys(const uint8_t *keys)
{
    if (!active)
        post_keys(keys);
}

/* ---- the probe ---- */
/* a screenshot as the hook takes one: <out>/shot.req names it, run.py grabs
 * the display (the last presented frame) and deletes the file */
/* a note in events.txt at the current step (the Vita's START+SELECT screenshot, so that a
 * recording names the step the player saw something at); nothing when no scenario runs */
void sr2h_note(const char *what)
{
    if (active)
        sr2t_event(&T, "%s", what);
}

static void take_shot(const char *name)
{
    char req[600];
    FILE *f;
    int i;
    if (!shots) {
        sr2t_event(&T, "shot %s skipped", name);
        return;
    }
    hal_gfx_sync();                     /* a render thread's picture is a frame late otherwise */
    /* SR2H_FULLSHOT=1 (a diagnostic): the picture also at the size the game
     * draws it, read from the render target (<name>_full.ppm in the run's
     * folder): run.py's shot is the 640x480 window, which scales a larger
     * picture down (the seams of the menus' tiles at 1280x720) */
    static int full = -1;
    if (full < 0)
        full = getenv("SR2H_FULLSHOT") && atoi(getenv("SR2H_FULLSHOT")) != 0;
    if (full && hal_gfx_w && hal_gfx_h) {
        const uint32_t w = hal_gfx_w, h = hal_gfx_h;
        uint8_t *px = (uint8_t *)malloc((size_t)w * h * 4);
        snprintf(req, sizeof req, "%s/%s_full.ppm", T.outdir, name);
        if (px && (f = fopen(req, "wb"))) {
            hal_gfx_read(px);
            fprintf(f, "P6\n%u %u\n255\n", w, h);
            for (size_t k = 0; k < (size_t)w * h; k++)
                fwrite(px + 4 * k, 1, 3, f);
            fclose(f);
        }
        free(px);
    }
    snprintf(req, sizeof req, "%s/shot.req", T.outdir);
    if (!(f = fopen(req, "w")))
        return;
    fprintf(f, "%s %u\n", name, T.frame - 1);
    fclose(f);
    for (i = 0; i < 12000 && access(req, F_OK) == 0; i++)        /* 60 s */
        usleep(5000);
    sr2t_event(&T, "shot %s%s", name, i == 12000 ? " TIMEOUT" : "");
}

/* the game ends itself (ExitProcess) before the scenario's quit: the same
 * close as a quit, so nothing written is lost */
static void on_exit_process(int code)
{
    (void)code;
    catchup_report();
    bench_close();
    if (rec_f)
        fflush(rec_f);
    sr2t_close(&T);
    dxrec_flush();
#ifdef SR2_HOTPROBE
    sr2hp_dump();
#endif
    if (sr2_harness_quit_hook)
        sr2_harness_quit_hook();
}

static void on_step(void)
{
    char shot[SR2T_NAME];
    int act = sr2t_step(&T, shot, sizeof shot);
    if (act & SR2T_ACT_KEYS)
        post_keys(T.keys);
    if (rec_f) {
        record_step();
        post_keys(rec_cur);                     /* the menus' text keys too */
    }
    if (act & SR2T_ACT_SHOT)
        take_shot(shot);
    if (act & SR2T_ACT_QUIT) {
        catchup_report();
        bench_close();
        if (rec_f)
            fflush(rec_f);
        sr2t_close(&T);
        dxrec_flush();
#ifdef SR2_HOTPROBE
        sr2hp_dump();
#endif
        if (sr2_harness_quit_hook)
            sr2_harness_quit_hook();
        fflush(NULL);
        _exit(0);
    }
}

/* the ddraw record's clock (src/dx6/dxrec.c), as the hook's sr2h_now */
static void harness_now(uint32_t *step, uint32_t *frame)
{
    *step = T.frame;
    *frame = n_frames;
}

#ifdef SR2_PROF
void sr2_prof_step(void);               /* platform/common/prof.c */
#endif

void recomp_enter_watch(uint32_t va, uint32_t caller)
{
#ifdef SR2_PROF
    /* the performance probe counts the gate's steps with no scenario running */
    if (va == STEP_ADDR && caller == GATE_FUNC)
        sr2_prof_step();
#endif
    if (!active)
        return;
    if (va == STEP_ADDR && caller == GATE_FUNC) {
        if (!game_tid)
            game_tid = hle_thread_id();
        if (bench_csv && !b_step) {
            b_step = now_us();
            PHASE(WK_PH_HARNESS);
            on_step();
            PHASE(WK_PH_GAME);
            const uint64_t h = now_us() - b_step;
            b_harness += h;
            d3d_idle_us += (uint32_t)h;     /* src/dx6/d3d.c's adaptive distance: not the game's work */
        } else {
            on_step();
        }
    }
    if (va == FRAME_ADDR) {
        if (bench_csv)
            bench_frame();
        if (T.lockstep)
            on_frame();
    }
    if (va == DRAW_ADDR && caller == FRAME_ADDR && bench_csv && !b_draw)
        b_draw = now_us();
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
    if (!active)
        return NULL;
    if (!rec_f)
        return T.keys;
    /* the game paused (a race's pause menu: frames, no step for half a second): the player's
     * keys go straight to it, not recorded (a scenario's clock is its steps: its replay stops
     * there), so the pause's menu answers (owner 2026-11-15: stuck in it) */
    if (n_frames - rec_step_frames > 30) {
        static uint32_t said_at;
        if (said_at != T.frame) {
            said_at = T.frame;
            sr2t_event(&T, "paused at step %u: the keys not recorded until the steps go on", T.frame);
        }
        return rec_live;
    }
    return rec_cur;
}

/* before recomp_host_init (the clock's names win over win32hle's) */
void sr2_harness_register(void)
{
    win32hle_register(clock_shims);
    sr2_autosave_register();
}

/* after the exe is mapped and bound */
void sr2_harness_start(void)
{
    const char *scen = getenv("SR2H_SCENARIO"), *out = getenv("SR2H_OUT");
    char err[256];
    const char *wm = getenv("SR2H_WMKEYS"), *sh = getenv("SR2H_SHOTS"), *bench = getenv("SR2H_BENCH");
    wmkeys = !(wm && *wm == '0');
    shots = !(sh && *sh == '0');
#ifdef SR2_PROF
    watch(STEP_ADDR);                   /* sr2_prof_step, even without a scenario */
#endif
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
    {
        const char *rec = getenv("SR2H_RECORD"), *fast = getenv("SR2H_RECORD_FAST");
        if (rec && *rec && !(rec_f = fopen(rec, "w"))) {
            fprintf(stderr, "[harness] cannot write %s\n", rec);
            exit(3);
        }
        if (rec_f) {
            setvbuf(rec_f, NULL, _IOFBF, 1u << 20);  /* a race's keys held: written at the screen's end */
            extern void (*sr2_screen_hook)(void);   /* modules.c */
            rec_prev_screen_hook = sr2_screen_hook;
            sr2_screen_hook = rec_screen;
        }
        rec_fast = fast && *fast == '1';
        if (rec_f)
            fprintf(stderr, "[harness] recording the player's keys to %s%s\n", rec, rec_fast ? " (no pacing)" : ", 60 steps a second");
    }
    if (bench && *bench == '1') {
        char path[600];
        snprintf(path, sizeof path, "%s/bench.csv", out);
        if (!(bench_csv = fopen(path, "w"))) {
            fprintf(stderr, "[harness] cannot write %s\n", path);
            exit(3);
        }
        setvbuf(bench_csv, NULL, _IOFBF, 1 << 20);
        /* src/trace is the hook's too (rules.md #19, #30): its files get the
         * large buffers here, flushed first (only a header is written yet) */
        fflush(T.trace);
        setvbuf(T.trace, NULL, _IOFBF, 1 << 20);
        fflush(T.events);
        setvbuf(T.events, NULL, _IOFBF, 1 << 20);
#ifdef SR2_WORK
        sr2_work_laps = hal_option("work_laps", 0) != 0;
        fprintf(stderr, "[bench] d3d_draw's timed laps %s (options.txt work_laps)\n", sr2_work_laps ? "on" : "off: the ph_* columns only");
        fprintf(bench_csv, "frame,step,pre_us,gate_us,draw_us,render_wait_us,harness_us,diag," WK_NAMES "," WR_NAMES HP_COLS "\n");
        for (int i = 0; i < WR_COUNT; i++)      /* the r_* columns count from here */
            work_r_seen[i] = sr2_work_r[i];
#else
        fprintf(bench_csv, "frame,step,pre_us,gate_us,draw_us,render_wait_us,harness_us,diag" HP_COLS "\n");
#endif
        watch(DRAW_ADDR);
    }
    for (int i = 0; i < T.ncounters; i++)
        watch(T.counters[i].addr);
    if (T.lockstep) {
        if (&sr2_gate_pacing)
            sr2_gate_pacing = 1;        /* the game's pacing: the baselines' */
        uint32_t q = iat_slot("KERNEL32.dll", "QueryPerformanceCounter"), t = iat_slot("WINMM.dll", "timeGetTime");
        if (q)
            MEM32(q) = hle_resolve("sr2.lockstep.QueryPerformanceCounter");
        if (t)
            MEM32(t) = hle_resolve("sr2.lockstep.timeGetTime");
        uint32_t g = iat_slot("KERNEL32.dll", "GetTickCount");
        if (g)
            MEM32(g) = hle_resolve("sr2.lockstep.GetTickCount");
        uint32_t p = iat_slot("KERNEL32.dll", "GetProcAddress");
        if (p) {
            real_getproc = MEM32(p);
            MEM32(p) = hle_resolve("sr2.lockstep.GetProcAddress");
        }
        qpc_base = vclock = real_ticks();
    }
    sr2t_event(&T, "native harness: scenario %s, %d commands, %d regions, %d counters, clock %s%s",
               scen, T.ncmds, T.nregions, T.ncounters, T.lockstep ? "lockstep" : "real", bench_csv ? ", bench" : "");
    dx6_now = harness_now;
    hle_on_exit = on_exit_process;
    active = 1;
}
