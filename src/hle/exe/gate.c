/* exe/gate.c — the frame gate exe:0x4287f0 in C (owner, 2026-11-13: « rewrite it before
 * improving it, behind a build flag of its own, on by default »: SR2_GATE, GATE=1 in the
 * Makefiles). Spec, written from our analysis: docs/game/hle/exe/gate.md. Its own
 * translation unit, in every build that has the flag (not a Game HLE routine: game_hle.h
 * hooks it apart from the registry's list).
 *
 * The gate (ecx its object: +0 the scene root a step updates, +0xc the input device, +0x1c
 * the time the last frame ended, +0x24 the budget of one step, 1/60 s in clock ticks) runs
 * the frame's step, presents, runs up to four catch-up steps without drawing when the frame
 * is late, then waits for the frame's end on the clock (0x4287a0 reads it).
 *
 * Two pacings (sr2_gate_pacing, set by the harness from options.txt `catchup`):
 * 1. **the game's** (exact: registers, flags, stack and memory as the lifted code leaves
 *    them; lockstep runs always use it). A frame late by any amount runs a catch-up step and
 *    then waits for the end of the *next* 1/60 s: a frame of 17 ms is shown for 33 ms, so a
 *    machine near its limit flips between 60 and 30 pictures a second.
 * 2. **smooth** (the improvement): the frames' ends kept on the 60 Hz line. A frame's
 *    lateness is carried as a debt (less than one step) that the next frames repay by
 *    waiting less; a catch-up step runs only when the debt reaches a whole step. A 17 ms
 *    frame then costs no picture; steady 20 ms frames give 5 pictures for 6 steps (50 a
 *    second), not 30. The same calls in the same order (step, input, present, clock): only
 *    how many catch-up steps and how long the wait differ, as on a machine of another speed.
 * (0, `catchup=0`, is the game's gate under the harness's held clock: platform/common/harness.c.) */
#include <stdint.h>
#include <stdio.h>
#include "recomp_types.h"
#include "recomp_funcs.h"

#define GATE_RUNNING 0x004D6A3Cu        /* in a race: present, catch-up and pause tests only then */
#define GATE_PAUSED 0x004D6A6Cu
#define GATE_DEBUG 0x005A2660u
#define GATE_NOPRESENT 0x004E68FCu
#define GATE_DEVICE 0x0050B118u         /* MGameD3D's device: +0x80 present, +0x88 after it */
#define GATE_STEPS 0x004B2354u          /* steps a frame (1, or 2 in the 30 Hz setting); 0: no wait */
#define GATE_CATCHUP 0x004D6930u        /* catch-up allowed */
#define GATE_NETBEHIND 0x004EACA8u      /* network: this machine behind, one more step */

int sr2_gate_pacing = 1;                /* 1 the game's, 2 smooth (harness.c sets it) */
uint32_t sr2_gate_debt;                 /* smooth: ticks the last frame ended after the 60 Hz line */
uint32_t sr2_gate_steps[6];             /* frames by their steps (1 to 5) */
uint32_t sr2_gate_gap[3];               /* frames by the clock between two ends: ≤ 1.1, ≤ 2.1, more steps */

static inline void push(uint32_t v)
{
    g_esp -= 4;
    MEM32(g_esp) = v;
}

static inline uint32_t pop(void)
{
    const uint32_t v = MEM32(g_esp);
    g_esp += 4;
    return v;
}

static inline void f_test(uint32_t v)
{
    g_flag_k = FK_TEST, g_flag_a = v, g_flag_b = v, g_flag_cf = 0;
}

static inline void f_cmp(uint32_t a, uint32_t b)       /* cmp a, b / sub a, b */
{
    g_flag_k = FK_CMP, g_flag_a = a, g_flag_b = b, g_flag_cf = (uint32_t)(a < b);
}

static inline uint32_t imul_f(uint32_t a, uint32_t b)  /* imul r, r/m32: the product, OF = CF */
{
    const int64_t r = (int64_t)(int32_t)a * (int32_t)b;
    const uint32_t ov = r != (int32_t)r;
    g_flag_k = FK_EFLAGS, g_flag_a = ov ? 0x801u : 0u, g_flag_b = 0, g_flag_cf = ov;
    return (uint32_t)r;
}

static inline void f_dec(uint32_t old)
{
    g_flag_k = FK_DEC, g_flag_a = old, g_flag_b = 1;
}

static inline void f_inc(uint32_t old)
{
    g_flag_k = FK_INC, g_flag_a = old, g_flag_b = 1;
}

static void call(recomp_func_t fn)      /* a lifted call: the dummy return slot, g_cur_func kept */
{
    const uint32_t caller = g_cur_func;
    push(RECOMP_RETADDR);
    fn();
    g_cur_func = caller;
}

static void icall(uint32_t va)          /* call [m32] as RECOMP_ICALL makes it */
{
    recomp_func_t fn;
    RECOMP_RESOLVE(va, fn);
    if (!fn) {
        fprintf(stderr, "ICALL: unresolved VA 0x%08X from 0x%08X\n", va, g_cur_func);
        g_eax = 0;
        return;
    }
    call(fn);
}

static void step(void)                  /* ecx = [esi]; call 0x470fd0 */
{
    g_ecx = MEM32(g_esi);
    call(sub_00470FD0);
}

int sr2_harness_clock_skip(uint32_t n) __attribute__((weak));   /* platform/common/harness.c: lockstep */
extern int d3d_adapt_on;                /* src/dx6/d3d.c: the adaptive draw distance */
extern uint32_t d3d_idle_us;
extern uint32_t d3d_catchup_n;          /* src/dx6/d3d/detail.c: the catch-up steps, for its log */
uint64_t hal_now_us(void);

static uint32_t clock_read(void)        /* ecx = esi; call 0x4287a0 */
{
    g_ecx = g_esi;
    call(sub_004287A0);
    return g_eax;
}

int sr2_gate_run(void)
{
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    const int smooth = sr2_gate_pacing == 2;
    g_eax = MEM32(GATE_RUNNING);
    f_test(g_eax);
    push(g_ebx);
    push(g_esi);
    push(g_edi);
    g_esi = g_ecx;
    g_ebx = 1;
    const uint32_t last = MEM32(g_esi + 0x1C);
    /* smooth: the debt carried from the last frame, taken off this one's wait */
    const uint32_t debt = smooth ? sr2_gate_debt : 0;

    /* the frame's step, then the present (in a race, unless paused or in the debug view) */
    if (!g_eax) {
        step();
    } else {
        g_eax = MEM32(GATE_PAUSED);
        f_test(g_eax);
        if (!g_eax) {
            g_eax = MEM32(GATE_DEBUG);
            f_test(g_eax);
            if (!g_eax)
                step();
        }
        g_eax = MEM32(GATE_NOPRESENT);
        f_test(g_eax);
        if (!g_eax) {
            g_eax = MEM32(GATE_DEVICE);
            g_ecx = MEM32(g_eax);
            push(g_eax);
            icall(MEM32(g_ecx + 0x80));
            g_eax = MEM32(GATE_DEVICE);
            g_edx = MEM32(g_eax);
            push(g_eax);
            icall(MEM32(g_edx + 0x88));
        }
    }

    /* the catch-up: in a race, not paused nor in the debug view, a wait asked and allowed */
    int wait = 1;
    g_eax = MEM32(GATE_RUNNING);
    f_test(g_eax);
    if (g_eax) {
        g_eax = MEM32(GATE_PAUSED);
        f_test(g_eax);
        if (!g_eax) {
            g_eax = MEM32(GATE_DEBUG);
            f_test(g_eax);
            if (!g_eax) {
                g_edi = MEM32(GATE_STEPS);
                f_test(g_edi);
                if (!g_edi) {
                    wait = 0;               /* no step count: no catch-up, no wait */
                    goto end;
                }
                g_eax = MEM32(GATE_CATCHUP);
                f_test(g_eax);
                if (g_eax) {
                    g_eax = MEM32(GATE_NETBEHIND);
                    f_dec(g_edi);
                    g_edi--;
                    f_test(g_eax);
                    if (g_eax) {
                        const uint64_t c0 = d3d_adapt_on ? hal_now_us() : 0;
                        step();
                        MEM32(GATE_NETBEHIND) = 0;
                        if (c0)
                            d3d_idle_us += (uint32_t)(hal_now_us() - c0), d3d_catchup_n++;
                    }
                    for (;;) {
                        f_cmp(g_edi, 1);
                        if ((int32_t)g_edi < 1) {   /* the frame's own steps run: is it late? */
                            g_eax = clock_read();
                            const uint32_t l = MEM32(g_esi + 0x1C);
                            f_cmp(g_eax, l);
                            g_eax -= l;
                            g_ecx = imul_f(MEM32(g_esi + 0x24), g_ebx);
                            f_cmp(g_eax, g_ecx);
                            /* the game's: late by anything; smooth: a whole step behind the line */
                            if (smooth ? (uint64_t)g_eax + debt < (uint64_t)g_ecx + MEM32(g_esi + 0x24)
                                       : g_eax <= g_ecx)
                                break;
                        }
                        f_cmp(g_ebx, 5);
                        if (g_ebx >= 5)
                            break;
                        g_eax = MEM32(GATE_CATCHUP);
                        f_test(g_eax);
                        if (!g_eax)
                            break;
                        g_ecx = MEM32(g_esi + 0xC);
                        g_edx = MEM32(g_ecx);
                        f_dec(g_edi);
                        g_edi--;
                        f_inc(g_ebx);
                        g_ebx++;
                        /* (2026-11-27, owner: « after the GO it stays at 80 % with room to spare ») the
                         * catch-up steps are not the frame's work for the adaptive detail: in real time
                         * one more race step pushed a frame past 16.67 ms, lowered at once, and the
                         * window never came back under 14.5 ms; a lockstep bench never runs them */
                        const uint64_t c0 = d3d_adapt_on ? hal_now_us() : 0;
                        icall(MEM32(g_edx + 8));    /* the input read for the extra step */
                        step();
                        if (c0)
                            d3d_idle_us += (uint32_t)(hal_now_us() - c0), d3d_catchup_n++;
                    }
                }
            }
        }
    }

    /* the wait for the frame's end: ebx steps of budget after the last end (smooth: less the debt) */
    g_eax = MEM32(GATE_STEPS);
    f_test(g_eax);
    if (!g_eax) {
        wait = 0;
    } else {
        g_eax = clock_read();
        g_edi = MEM32(g_esi + 0x1C);
        g_ecx = imul_f(g_ebx, MEM32(g_esi + 0x24));
        f_cmp(g_eax, g_edi);
        g_eax -= g_edi;
        f_cmp(g_eax, g_ecx);
        if (!(smooth ? (uint64_t)g_eax + debt > g_ecx : g_eax > g_ecx)) {
            const uint64_t w0 = d3d_adapt_on ? hal_now_us() : 0;
            do {
                g_eax = clock_read();
                const uint32_t l = MEM32(g_esi + 0x1C);
                f_cmp(g_eax, l);
                g_eax -= l;
                g_edx = imul_f(g_ebx, MEM32(g_esi + 0x24));
                f_cmp(g_eax, g_edx);
                /* lockstep, the clock read through QueryPerformanceCounter ([+0x28]): one tick a
                 * read, so the reads up to the deadline are skipped and the next one ends the
                 * spin with the value it would have had (the harness's clock_skip) */
                if (!smooth && g_eax < g_edx && g_edx - g_eax > 1 && MEM32(g_esi + 0x28) && sr2_harness_clock_skip)
                    (void)sr2_harness_clock_skip(g_edx - g_eax);
            } while (smooth ? (uint64_t)g_eax + debt <= g_edx : g_eax <= g_edx);
            if (w0)                     /* the wait is not the frame's work */
                d3d_idle_us += (uint32_t)(hal_now_us() - w0);
        }
    }
end:
    g_eax = clock_read();
    {
        const uint32_t budget = MEM32(g_esi + 0x24), took = g_eax - last;
        if (smooth) {
            /* how far this end falls after the 60 Hz line; a step or more (the catch-up
             * exhausted or not allowed, a loading frame) is dropped, as the game does */
            const int64_t behind = (int64_t)took + debt - (int64_t)g_ebx * budget;
            sr2_gate_debt = wait && behind > 0 && behind < budget ? (uint32_t)behind : 0;
        }
        if (g_ebx <= 5)
            sr2_gate_steps[g_ebx]++;
        if (budget)
            sr2_gate_gap[took <= budget + budget / 10 ? 0 : took <= 2 * budget + budget / 10 ? 1 : 2]++;
    }
    g_edi = pop();
    MEM32(g_esi + 0x1C) = g_eax;
    g_esi = pop();
    g_ebx = pop();
    g_esp += 4;                         /* ret */
    return 1;
}

/* The network is not worked on before M7 (rules.md #14; owner, 2026-11-20): MODE SELECT's
 * MULTI-PLAYER made the exe build the lobby screen (id 10, its factory 0x450c80 in the screen
 * table 0x4c9d4c, read by 0x451ef1), whose first call (0x43f880) reaches imports the port does
 * not have, and the game stopped. Every build: the lobby's factory runs MODE SELECT's instead (id 4,
 * 0x450700, which loads MainMode.dll), so the choice comes back to the menu. Never reached by the
 * oracle's scenarios (none chooses MULTI-PLAYER). TODO.md « owner requests » 1. */
int sr2_no_lobby(void)
{
    static int said;
    if (!said++)
        fprintf(stderr, "[sr2] MULTI-PLAYER: the network is not in this port yet; back to MODE SELECT\n");
    if (MEM32(g_esp) != RECOMP_RETADDR)
        return 0;
    const uint32_t caller = g_cur_func;
    sub_00450700();                             /* a tail call: the same stack (screen at [esp+4]), its ret ours */
    g_cur_func = caller;
    return 1;
}
