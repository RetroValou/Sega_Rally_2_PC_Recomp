/* hotprobe.c — the probes of hotprobe.h: the registry, the sampling thread, the
 * reports; with SR2FX, the shadow memory and the effects of each function.
 * Built only in a probe build (scripts/build_hotprobe.py, build_vita.py
 * --hotprobe). What a run writes:
 *
 *   hotprobe.txt (SR2HP_OUT)    a window every SR2_SAMPLE_SECONDS (default 10):
 *     C <ns on> <ns cold> <ns off> <calls>   once, first: the calibration (sr2hp_start):
 *                                  a probed call's cost against a plain one, hot (one
 *                                  record) and cold (records past the caches), and the
 *                                  cost of the probe switched off (hp_mode 0)
 *     W <no> <seconds> <samples> <idle> <render_wait> <thread samples...>
 *     M <on>                       the probe on (1) or off (0) in this window (hp_mode)
 *     F <frames> <us>              its frames (diagnostics' apart) and their work, summed
 *     T <module> <va> <calls in the window> <self samples> <incl samples>
 *     H <samples> <import>         time inside an import, by name
 *     S <frames> <slow frames> <threshold us> <samples in slow frames> <diag frames>
 *     s <module> <va> <self> <incl>   the same counts over the slow frames only
 *     h <samples> <import>            and the imports' (study/tools/hot_spikes.py)
 *     c <module> <va> <calls>         calls made in the slow frames
 *   hotprobe_fx.txt (SR2FX_OUT)  SR2FX: the whole run, rewritten each window
 *     (format: study/tools/hot_report.py, which reads both)
 *
 * The sampler reads another thread's shadow stack without a lock: an entry may
 * be stale, never invalid (a record lives for the whole run). */
#ifdef SR2_HOTPROBE
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "hotprobe.h"

extern const char *g_recomp_probe_host;
extern uint32_t g_recomp_probe_host_depth;
extern volatile int sr2_waiting_render;  /* platform/gl/gfx_thread.c */
void sr2_gfx_stall_check(void);

static sr2hp_rec *recs;
static uint32_t nrecs;

/* hp_mode (options.txt on the console, SR2_OPT_HP_MODE on the PC; owner, 2026-11-23: « measures
 * without the probe's slowdown, or with it known »): 1 on (the default, as before), 0 off for the
 * whole run (the probe compiled in but idle: the real times with the same binary and code layout,
 * the reference for study/tools/probe_cost.py), 2 a window on, a window off (the M line says which).
 * Off: each lifted entry and return costs a test, the sampler samples nothing, the frames' times
 * are still written (F). */
#ifndef SR2FX
volatile int sr2hp_on = 1;
uint32_t sr2hp_ncalls;
#endif
static int hp_mode = 1;
/* hp_mode 3 (the default since 2026-11-23, owner: « one run must give the times without the probe,
 * no setting changed between runs »): the probe on for one bench frame, off for the next. The off
 * frames' work is the real one, measured; the on frames give the profile; a frame's probed calls
 * are counted exactly (sr2hp_ncalls), so two neighbouring frames (lockstep: alike) give the cost a
 * call with everything in it (study/tools/probe_cost.py bench). bench.csv gets the columns hp and
 * hp_calls (harness.c); each window an `A <frames on> <us on> <calls on> <frames off> <us off>` line. */
static uint32_t fr_calls0;
static volatile uint32_t a_on_frames, a_off_frames, a_on_calls;
static volatile uint64_t a_on_us, a_off_us;
void sr2hp_frame_info(int *on, uint32_t *calls)
{
    *on = sr2hp_on;
    *calls = sr2hp_ncalls - fr_calls0;
}
void sr2hp_frame_flip(uint32_t us, int on, uint32_t calls)
{
    if (on)
        a_on_frames++, a_on_us += us, a_on_calls += calls;
    else
        a_off_frames++, a_off_us += us;
#ifndef SR2FX
    if (hp_mode == 3)
        sr2hp_on = !sr2hp_on;
#endif
    fr_calls0 = sr2hp_ncalls;
}
static double cal_on, cal_cold, cal_off;        /* ns a call (sr2hp_start's calibration) */
static uint32_t cal_n;
static uint64_t win_us;                         /* the window's frames' work (frame_close) */
static uint32_t win_frames;

#define MAX_THREADS 32
static sr2hp_ctx *ctxs[MAX_THREADS];
static uint32_t nctx;

/* ---- the sampler ---- */
#define HOSTS 256
static struct { const char *name; uint32_t n; } hosts[HOSTS];
static uint32_t samples, idle, render_wait, stamp;

/* The slow frames (« catch the heavy moments »): the
 * samples of the frame being drawn kept apart (fself, fincl, fhost), and at
 * its end, which the game's thread only announces (sr2hp_frame_end: a count
 * and a time), added to the slow frames' profile when the frame took more
 * than SR2HP_SPIKE_US (default 16 667: a 60 Hz frame). All on the sampler's
 * thread, nothing more on the game's. */
#define FTOUCH 8192
static sr2hp_rec *ftouched[FTOUCH];
static uint32_t nftouched, fmark = 1, fsamples;
static struct { const char *name; uint32_t n, f; } shosts[HOSTS];
static volatile uint32_t frame_seq, frame_us, frame_diag;
static uint32_t frame_seen, frames, slow_frames, slow_samples, diag_frames, spike_us = 16667;

/* The diagnostics' own writes: a frame in which the [prof]
 * report, a [freeze] line or this probe's window report was written holds
 * that writing's time (runs 27 and 28: most slow frames 120 frames apart).
 * Such a frame is counted apart (diag_frames) and kept out of the slow
 * frames' profile. prof.c counts its writes (absent without PROF=1); this
 * file counts its reports. */
extern volatile uint32_t sr2_prof_writes __attribute__((weak));
static volatile uint32_t hp_reports;

/* The calls made in the slow frames (are the slow frames slow by
 * drawing more, or by each call costing more?). The sampler keeps the
 * functions it has seen run (act, by first sample) and, at each frame's end,
 * how many calls each made since the last; added up over the slow frames.
 * A frame's end is seen up to a millisecond late, so a few calls of the next
 * frame may count in it. */
#define ACT_MAX 16384
static sr2hp_rec *act[ACT_MAX];
static uint32_t act_prev[ACT_MAX], act_slow[ACT_MAX], nact;
static uint8_t *act_in;                         /* by record id: in act */
static uint32_t act_in_cap;

static void act_add(sr2hp_rec *r)
{
    if (r->id >= act_in_cap) {
        uint32_t cap = act_in_cap ? act_in_cap : 4096;
        while (cap <= r->id)
            cap *= 2;
        uint8_t *p = (uint8_t *)realloc(act_in, cap);
        if (!p)
            return;
        memset(p + act_in_cap, 0, cap - act_in_cap);
        act_in = p, act_in_cap = cap;
    }
    if (act_in[r->id] || nact >= ACT_MAX)
        return;
    act_in[r->id] = 1;
    act[nact] = r, act_prev[nact] = r->calls, act_slow[nact] = 0;
    nact++;
}

void sr2hp_frame_end(uint32_t us)
{
    static uint32_t seen;
    const uint32_t w = (&sr2_prof_writes ? sr2_prof_writes : 0) + hp_reports;
    frame_diag = w != seen;
    seen = w;
    frame_us = us;
    __sync_synchronize();
    frame_seq++;
}

/* SR2HP_SPIKE_REL=<us>: a frame is slow when it took that much more than the
 * median of the 8 frames before it, not more than a fixed time: the isolated
 * peaks of a section whose every frame is over 16.67 ms (champ10_1's first
 * race) stand out from it. */
static uint32_t spike_rel, recent[8], nrecent;

static int over_recent(uint32_t us)
{
    if (nrecent < 8)
        return 0;
    uint32_t v[8];
    memcpy(v, recent, sizeof v);
    for (int i = 1; i < 8; i++)                 /* 8 values: an insertion sort */
        for (int k = i; k > 0 && v[k - 1] > v[k]; k--) {
            uint32_t t = v[k];
            v[k] = v[k - 1], v[k - 1] = t;
        }
    return us > (v[3] + v[4]) / 2 + spike_rel;
}

/* SR2HP_FRAME_DUMP_US=<us> (2026-11-25, the mid-race slow frames): each frame longer than that
 * written alone to SR2HP_FRAMES_OUT, its functions and imports by own samples (milliseconds):
 *     X <last bench step> <frame us> <samples>
 *     x <module> <va> <self> <incl>      (self or incl of 2 or more)
 *     xh <samples> <import>
 * The window's profiles see such a frame among the others; this says what that one did. */
static uint32_t dump_us;
static FILE *dump_out;
static void win_step_last(uint32_t *s);

static void frame_dump(void)
{
    if (!dump_out) {
        const char *n = getenv("SR2HP_FRAMES_OUT");
        dump_out = fopen(n ? n : "hotframes.txt", "w");
        if (!dump_out) {
            dump_us = 0;
            return;
        }
    }
    uint32_t step;
    win_step_last(&step);
    fprintf(dump_out, "X %u %u %u\n", step, frame_us, fsamples);
    for (uint32_t i = 0; i < nftouched; i++) {
        const sr2hp_rec *r = ftouched[i];
        if (r->fself >= 2 || r->fincl >= 2)
            fprintf(dump_out, "x %s 0x%08x %u %u\n", r->mod, r->va, r->fself, r->fincl);
    }
    for (int i = 0; i < HOSTS && shosts[i].name; i++)
        if (shosts[i].f)
            fprintf(dump_out, "xh %u %s\n", shosts[i].f, shosts[i].name);
    fflush(dump_out);
}

static void frame_close(void)                   /* the sampler: the frame that just ended */
{
    const int diag = frame_diag != 0;
    const int slow = !diag && (spike_rel ? over_recent(frame_us) : frame_us > spike_us);
    if (dump_us && !diag && frame_us > dump_us)
        frame_dump();
    if (!diag)
        recent[nrecent++ & 7] = frame_us, win_us += frame_us, win_frames++;
    frames++;
    if (diag)
        diag_frames++;
    if (slow)
        slow_frames++, slow_samples += fsamples;
    for (uint32_t i = 0; i < nact; i++) {
        const uint32_t c = act[i]->calls;
        if (slow)
            act_slow[i] += c - act_prev[i];
        act_prev[i] = c;
    }
    for (uint32_t i = 0; i < nftouched; i++) {
        sr2hp_rec *r = ftouched[i];
        if (slow)
            r->sself += r->fself, r->sincl += r->fincl;
        r->fself = r->fincl = 0;
    }
    for (int i = 0; i < HOSTS && shosts[i].name; i++) {
        if (slow)
            shosts[i].n += shosts[i].f;
        shosts[i].f = 0;
    }
    nftouched = 0, fsamples = 0, fmark++;
}

static void ftouch(sr2hp_rec *r)
{
    if (r->fmark != fmark) {
        r->fmark = fmark;
        if (r->id < act_in_cap ? !act_in[r->id] : 1)
            act_add(r);
        if (nftouched < FTOUCH)
            ftouched[nftouched++] = r;
    }
}

static void shost_count(const char *name)
{
    for (int i = 0; i < HOSTS; i++) {
        if (shosts[i].name == name) {
            shosts[i].f++;
            return;
        }
        if (!shosts[i].name) {
            shosts[i].name = name, shosts[i].f = 1;
            return;
        }
    }
}

static void host_count(const char *name)
{
    for (int i = 0; i < HOSTS; i++) {
        if (hosts[i].name == name) {
            hosts[i].n++;
            return;
        }
        if (!hosts[i].name) {
            hosts[i].name = name, hosts[i].n = 1;
            return;
        }
    }
}

__attribute__((unused)) static void sample(void)
{
    if (frame_seq != frame_seen) {
        frame_seen = frame_seq;
        frame_close();
    }
    samples++;
    if (sr2_waiting_render) {
        render_wait++;
        return;
    }
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    if (!c) {
        idle++;
        return;
    }
    c->samples++;
    fsamples++;
    uint32_t d = c->depth;
    const char *host = g_recomp_probe_host;
    int in_host = host && g_recomp_probe_host_depth == d;
    if (d > SR2HP_DEPTH)
        d = SR2HP_DEPTH;
    stamp++;
    for (uint32_t i = 0; i < d; i++) {
        sr2hp_rec *r = c->stack[i];
        if (r && r->stamp != stamp)
            r->stamp = stamp, r->incl++, r->fincl++, ftouch(r);
    }
    if (in_host)
        host_count(host), shost_count(host);
    else if (d && c->stack[d - 1])
        c->stack[d - 1]->self++, c->stack[d - 1]->fself++, ftouch(c->stack[d - 1]);
}

static int by_incl(const void *a, const void *b)
{
    const sr2hp_rec *x = *(sr2hp_rec *const *)a, *y = *(sr2hp_rec *const *)b;
    return x->incl < y->incl ? 1 : x->incl > y->incl ? -1 : 0;
}

/* the steps each window covers (the bench's frames, sr2hp_frame_calls): a line
 * "P <first> <last>" after its W line, so a window is placed in the scenario
 * (hot_report.py --steps). Written by the game's thread, read by the sampler:
 * a step at a window's edge may land in either. */
static volatile uint32_t win_first = UINT32_MAX, win_last;
static void win_step_last(uint32_t *s)
{
    *s = win_last;
}

__attribute__((unused)) static void report(unsigned window, double seconds)
{
    static sr2hp_rec **list;
    const char *name = getenv("SR2HP_OUT");
    uint32_t n = 0, cap = nrecs;
    list = (sr2hp_rec **)realloc(list, (cap + 1) * sizeof *list);
    if (!list)
        return;
    for (sr2hp_rec *r = recs; r && n < cap; r = r->next)
        if (r->incl || r->self)
            list[n++] = r;
    qsort(list, n, sizeof *list, by_incl);
    FILE *f = fopen(name && *name ? name : "hotprobe.txt", "a");
    if (f) {
        fprintf(f, "W %u %.2f %u %u %u", window, seconds, samples, idle, render_wait);
        for (uint32_t i = 0; i < nctx; i++)
            fprintf(f, " %u", ctxs[i]->samples);
        fprintf(f, "\n");
        fprintf(f, "M %d\nF %u %llu\n", hp_mode == 3 ? 3 : sr2hp_on, win_frames, (unsigned long long)win_us);
        fprintf(f, "A %u %llu %u %u %llu\n", a_on_frames, (unsigned long long)a_on_us, a_on_calls, a_off_frames,
                (unsigned long long)a_off_us);
        a_on_frames = a_off_frames = a_on_calls = 0, a_on_us = a_off_us = 0;
        if (win_first != UINT32_MAX)
            fprintf(f, "P %u %u\n", win_first, win_last);
        for (uint32_t i = 0; i < n; i++)
            fprintf(f, "T %s 0x%08x %u %u %u\n", list[i]->mod, list[i]->va, list[i]->calls - list[i]->calls_seen, list[i]->self, list[i]->incl);
        for (int i = 0; i < HOSTS && hosts[i].name; i++)
            fprintf(f, "H %u %s\n", hosts[i].n, hosts[i].name);
        fprintf(f, "S %u %u %u %u %u\n", frames, slow_frames, spike_us, slow_samples, diag_frames);
        for (sr2hp_rec *r = recs; r; r = r->next)
            if (r->sself || r->sincl)
                fprintf(f, "s %s 0x%08x %u %u\n", r->mod, r->va, r->sself, r->sincl);
        for (uint32_t i = 0; i < nact; i++)
            if (act_slow[i])
                fprintf(f, "c %s 0x%08x %u\n", act[i]->mod, act[i]->va, act_slow[i]);
        for (int i = 0; i < HOSTS && shosts[i].name; i++)
            if (shosts[i].n)
                fprintf(f, "h %u %s\n", shosts[i].n, shosts[i].name);
        fclose(f);
    }
    double pct = samples ? 100.0 / samples : 0;
    fprintf(stderr, "[hot] window %u: %u samples, %.1f%% idle, %.1f%% waiting for the render thread\n", window, samples, idle * pct, render_wait * pct);
    for (uint32_t i = 0; i < n && i < 15; i++)
        fprintf(stderr, "[hot] incl %5.1f%% self %5.1f%%  %-12s 0x%08x  %u calls\n", list[i]->incl * pct, list[i]->self * pct, list[i]->mod, list[i]->va,
                list[i]->calls - list[i]->calls_seen);
    if (frames)
        fprintf(stderr, "[hot] window %u: %u of %u frames over %u us (%u samples in them); %u frames with a diagnostic's writing, apart\n", window,
                slow_frames, frames, spike_us, slow_samples, diag_frames);
    hp_reports++;                       /* this report's writing: the frame it falls in is marked */
    for (sr2hp_rec *r = recs; r; r = r->next)
        r->calls_seen = r->calls, r->self = r->incl = 0, r->sself = r->sincl = 0;
    for (int i = 0; i < HOSTS; i++)
        shosts[i].n = 0;
    frames = slow_frames = slow_samples = diag_frames = 0;
    for (uint32_t i = 0; i < nact; i++)
        act_slow[i] = 0;
    for (uint32_t i = 0; i < nctx; i++)
        ctxs[i]->samples = 0;
    memset(hosts, 0, sizeof hosts);
    samples = idle = render_wait = 0;
    win_first = UINT32_MAX;
    win_us = 0, win_frames = 0;
#ifndef SR2FX
    if (hp_mode == 2)                   /* the next window the other way */
        sr2hp_on = !sr2hp_on;
#endif
}

static void *run(void *arg)
{
    unsigned period = (unsigned)(uintptr_t)arg, window = 0;
    struct timespec t0, now;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
#ifdef SR2FX
        sleep(period);                  /* no timing here: the effects' cost swamps it */
        sr2hp_dump();
        (void)now, (void)window, (void)t0;
#else
        usleep(1000);
        sr2_gfx_stall_check();
        if (sr2hp_on)
            sample();
        else if (frame_seq != frame_seen) {     /* the frames still closed: their times (F) */
            frame_seen = frame_seq;
            frame_close();
        }
        clock_gettime(CLOCK_MONOTONIC, &now);
        double s = (double)(now.tv_sec - t0.tv_sec) + (double)(now.tv_nsec - t0.tv_nsec) * 1e-9;
        if (s >= period) {
            report(++window, s);
            clock_gettime(CLOCK_MONOTONIC, &t0);
        }
#endif
    }
    return NULL;
}

/* The calls of every lifted function in each frame of a step range
 * (SR2HP_CALLS=from-to, into SR2HP_CALLS_OUT, default hotprobe_calls.txt):
 *     F <step>
 *     c <module> <va> <calls in that frame>
 * Counts, not times: the same on any machine for the same build and scenario
 * (lockstep), so the PC can say what a console's slow frame does more of
 * (study/tools/call_spikes.py). Called by the game's thread at each bench
 * frame's end; calls of other threads in that span count too. */
static void tag_frame(uint32_t step);
void sr2hp_frame_calls(uint32_t step)
{
    if (win_first == UINT32_MAX)
        win_first = step;
    win_last = step;
    tag_frame(step);
    static int on = -1;
    static uint32_t from, to, *prev, cap;
    static FILE *out;
    if (on < 0) {
        const char *r = getenv("SR2HP_CALLS");
        on = 0;
        if (r && sscanf(r, "%u-%u", &from, &to) == 2 && to >= from) {
            const char *n = getenv("SR2HP_CALLS_OUT");
            out = fopen(n && *n ? n : "hotprobe_calls.txt", "w");
            on = out != NULL;
            if (on)
                fprintf(stderr, "[hot] the calls of every function in each frame of steps %u-%u\n", from, to);
        }
    }
    if (!on || step + 1 < from || step > to)
        return;
    if (nrecs + 1 > cap) {
        uint32_t c = cap ? cap : 1u << 15;
        while (c < nrecs + 1)
            c *= 2;
        uint32_t *p = (uint32_t *)realloc(prev, c * sizeof *p);
        if (!p)
            return;
        memset(p + cap, 0, (c - cap) * sizeof *p);
        prev = p, cap = c;
    }
    const int dump = step >= from;
    if (dump)
        fprintf(out, "F %u\n", step);
    for (sr2hp_rec *r = recs; r; r = r->next) {
        const uint32_t c = r->calls;
        if (dump && c != prev[r->id])
            fprintf(out, "c %s 0x%08x %u\n", r->mod, r->va, c - prev[r->id]);
        prev[r->id] = c;
    }
    if (step == to)
        fflush(out);
}

/* Which functions serve the simulation and which only the rest of the frame
 * (owner, 2026-11-09: « the routines that could serve the graphics and not
 * the game's logic »). Over the steps of SR2HP_TAG=from-to, each lifted
 * function's calls are counted twice: under the simulation step (exe
 * 0x470fd0 on the shadow stack, rules.md #21) and on a thread that runs the
 * step, outside it (the drawing walk, the HUD, the frame's own code). A
 * function at depth > d while the step was entered at depth d is under it:
 * reaching that depth overwrote the stack slot d, so a slot still holding the
 * step is the step still running. Written at exit to SR2HP_TAG_OUT (default
 * hotprobe_tag.txt): T <module> <va> <under the step> <outside it>. Calls of
 * other threads (sound) are left out. */
volatile int sr2hp_tag_on;
static sr2hp_rec *step_rec, *gate_rec;
static uint32_t tag_from, tag_to, tag_asked;

void sr2hp_tag(sr2hp_rec *r, sr2hp_ctx *c, uint32_t depth)
{
    if (!step_rec && r->va == 0x470FD0u && !strcmp(r->mod, "exe"))
        step_rec = r;
    if (!gate_rec && r->va == 0x4287F0u && !strcmp(r->mod, "exe"))
        gate_rec = r;
    /* a step is 0x470fd0 called by the frame gate (rules.md #21); its other,
     * nested calls are ordinary calls (under the step or not) */
    if (r == step_rec && depth > 0 && depth <= SR2HP_DEPTH && gate_rec && c->stack[depth - 1] == gate_rec) {
        c->step_depth = depth + 1;
        r->in_step++;
        return;
    }
    if (!c->step_depth)
        return;                         /* a thread that never ran the step */
    const uint32_t d = c->step_depth - 1;
    if (depth > d && d < SR2HP_DEPTH && c->stack[d] == step_rec)
        r->in_step++;
    else
        r->out_step++;
}

static void tag_dump(void)
{
    const char *n = getenv("SR2HP_TAG_OUT");
    FILE *f = fopen(n && *n ? n : "hotprobe_tag.txt", "w");
    if (!f)
        return;
    fprintf(f, "# steps %u-%u: module va calls-under-the-step calls-outside-it (the game's thread)\n", tag_from, tag_to);
    for (sr2hp_rec *r = recs; r; r = r->next)
        if (r->in_step || r->out_step)
            fprintf(f, "T %s 0x%08x %u %u\n", r->mod, r->va, r->in_step, r->out_step);
    fclose(f);
}

/* the harness's frame end (sr2hp_frame_calls): the tagging on within the range */
static void tag_frame(uint32_t step)
{
    if (!tag_asked) {
        tag_asked = 1;
        const char *t = getenv("SR2HP_TAG");
        if (!t || sscanf(t, "%u-%u", &tag_from, &tag_to) != 2 || tag_to < tag_from)
            tag_from = 1, tag_to = 0;
        else
            fprintf(stderr, "[hot] each function's calls under the step and outside it, steps %u-%u\n", tag_from, tag_to);
    }
    if (tag_to < tag_from)
        return;
    sr2hp_tag_on = step + 1 >= tag_from && step < tag_to;
    if (step == tag_to)
        tag_dump();
}

/* The calibration (2026-11-23): what a probed call costs on this machine, in this build. Two
 * functions alike but for the probe's entry, called N times each; hot: always the same record;
 * cold: 16 384 records in turn (2.6 MB, past the console's L2), as the game's thousands of functions
 * leave them; off: the probe compiled in, switched off. Made on the thread that starts the probe
 * (the game's), before the sampler runs; its records are never registered (no report shows them). */
int hal_option(const char *name, int def);
#ifndef SR2FX
#define CAL_RECS 16384u
static sr2hp_rec *cal_recs;
static volatile uint32_t cal_sink;
__attribute__((noinline)) static void cal_plain(sr2hp_rec *r)
{
    cal_sink += r->va;
}
__attribute__((noinline)) static void cal_probed(sr2hp_rec *r)
{
    sr2hp_frame _hp_f __attribute__((cleanup(sr2hp_leave)));
    _hp_f.c = 0;
    if (__builtin_expect(sr2hp_on, 1)) {
        r->calls++;
        sr2hp_ctx *_hp_c = (sr2hp_ctx *)g_recomp_probe_ctx;
        if (__builtin_expect(!_hp_c, 0))
            _hp_c = sr2hp_new_ctx();
        _hp_f.c = _hp_c;
        _hp_f.depth = _hp_c->depth;
        if (_hp_f.depth < SR2HP_DEPTH)
            _hp_c->stack[_hp_f.depth] = r;
        _hp_c->depth = _hp_f.depth + 1;
        if (__builtin_expect(sr2hp_tag_on, 0))
            sr2hp_tag(r, _hp_c, _hp_f.depth);
    }
    cal_sink += r->va;
}
static double cal_ns(void (*fn)(sr2hp_rec *), uint32_t n, uint32_t stride)
{
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (uint32_t i = 0; i < n; i++)
        fn(&cal_recs[(i * stride) & (CAL_RECS - 1)]);
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((double)(b.tv_sec - a.tv_sec) * 1e9 + (double)(b.tv_nsec - a.tv_nsec)) / n;
}
static void calibrate(void)
{
    if (!(cal_recs = (sr2hp_rec *)calloc(CAL_RECS, sizeof *cal_recs)))
        return;
    for (uint32_t i = 0; i < CAL_RECS; i++)
        cal_recs[i].va = i, cal_recs[i].mod = "cal", cal_recs[i].id = 0xFFFFFFFFu;
    const uint32_t n = 1u << 20;
    const int was = sr2hp_on;
    /* each probed measure against the plain one made right before it (the same disturbance),
     * the least of seven: a machine's other work only ever adds time */
    double best_on = 1e9, best_cold = 1e9, best_off = 1e9;
    for (int k = 0; k < 7; k++) {
        sr2hp_on = 1;
        double plain = cal_ns(cal_plain, n, 0);
        const double on = cal_ns(cal_probed, n, 0) - plain;
        const double plain_cold = cal_ns(cal_plain, n, 977);
        const double cold = cal_ns(cal_probed, n, 977) - plain_cold;
        sr2hp_on = 0;
        plain = cal_ns(cal_plain, n, 0);
        const double off = cal_ns(cal_probed, n, 0) - plain;
        best_on = on < best_on ? on : best_on, best_cold = cold < best_cold ? cold : best_cold;
        best_off = off < best_off ? off : best_off;
    }
    best_on = best_on < 0 ? 0 : best_on, best_cold = best_cold < 0 ? 0 : best_cold, best_off = best_off < 0 ? 0 : best_off;
    sr2hp_on = was;
    cal_on = best_on, cal_cold = best_cold, cal_off = best_off, cal_n = n;
    const char *name = getenv("SR2HP_OUT");
    FILE *f = fopen(name && *name ? name : "hotprobe.txt", "a");
    if (f) {
        fprintf(f, "C %.1f %.1f %.1f %u\n", cal_on, cal_cold, cal_off, cal_n);
        fclose(f);
    }
    fprintf(stderr, "[hot] calibration: a probed call costs %.1f ns more (hot), %.1f ns (cold records), %.1f ns with the probe off (hp_mode 0)\n",
            cal_on, cal_cold, cal_off);
}
#endif

void sr2hp_start(void)
{
    hp_mode = hal_option("hp_mode", 3);
    hp_mode = hp_mode < 0 || hp_mode > 3 ? 3 : hp_mode;
#ifndef SR2FX
    calibrate();
    sr2hp_on = hp_mode != 0;
#else
    hp_mode = 1;
#endif
    fprintf(stderr, "[hot] hp_mode %d: the probe %s\n", hp_mode,
            hp_mode == 1 ? "on" : hp_mode == 0 ? "off (the real times; F lines)" : hp_mode == 2 ? "on and off a window each (M lines)"
            : "on and off a bench frame each (bench.csv hp, hp_calls; A lines): the real times and the profile in one run");
    const char *spk = getenv("SR2HP_SPIKE_US");
    if (spk && atoi(spk) > 0)
        spike_us = (uint32_t)atoi(spk);
    const char *fd = getenv("SR2HP_FRAME_DUMP_US");
    if (fd && atoi(fd) > 0)
        dump_us = (uint32_t)atoi(fd);
    const char *rel = getenv("SR2HP_SPIKE_REL");
    if (rel && atoi(rel) > 0)
        spike_rel = (uint32_t)atoi(rel);
    const char *sec = getenv("SR2_SAMPLE_SECONDS");
    unsigned period = sec && atoi(sec) > 0 ? (unsigned)atoi(sec) : 10;
    pthread_t t;
    if (pthread_create(&t, NULL, run, (void *)(uintptr_t)period) == 0)
    {
        if (spike_rel)
            fprintf(stderr, "[hot] the lift's shadow stacks sampled every millisecond, a window every %u s; slow frames (%u us over the median of the 8 before) profiled apart\n", period, spike_rel);
        else
            fprintf(stderr, "[hot] the lift's shadow stacks sampled every millisecond, a window every %u s; slow frames over %u us profiled apart\n", period, spike_us);
    }
}

#ifndef SR2FX
void sr2hp_register(sr2hp_rec *r)
{
    r->id = ++nrecs;
    r->next = recs;
    __sync_synchronize();
    recs = r;
}

/* The natives run through a dispatcher (src/hle/hle_dispatch.h SR2HP_NATIVE): a record each, made
 * at the first call (module « n:<stem> », the routine's address), on the shadow stack while the
 * native code runs. The table is filled under a spin lock (any guest thread); the counts plain. */
#define NR_BITS 11
static struct { uint32_t va; const char *mod; sr2hp_rec *r; } nr[1u << NR_BITS];
static volatile int nr_lock;
static sr2hp_rec *native_rec(const char *module, uint32_t va)
{
    const uint32_t mask = (1u << NR_BITS) - 1;
    uint32_t k = (va * 2654435761u) >> (32 - NR_BITS);
    for (uint32_t n = 0; n <= mask; n++, k = (k + 1) & mask) {
        sr2hp_rec *r = nr[k].r;
        if (r && nr[k].va == va && (nr[k].mod == module || !strcmp(nr[k].mod, module)))
            return r;
        if (!r) {
            while (__sync_lock_test_and_set(&nr_lock, 1))
                ;
            if (!nr[k].r) {
                char *tag = (char *)malloc(strlen(module) + 3);
                sr2hp_rec *x = (sr2hp_rec *)calloc(1, sizeof *x);
                if (!tag || !x)
                    abort();
                strcpy(tag, "n:"), strcat(tag, module);
                x->va = va, x->mod = tag;
                sr2hp_register(x);
                nr[k].va = va, nr[k].mod = module;
                __sync_synchronize();
                nr[k].r = x;
            }
            __sync_lock_release(&nr_lock);
            k = (k - 1) & mask;                 /* look at this slot again */
        }
    }
    return NULL;
}

uint32_t sr2hp_native_push(const char *module, uint32_t va)
{
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    if (!c)
        c = sr2hp_new_ctx();
    const uint32_t d = c->depth;
    if (!sr2hp_on)
        return d;
    sr2hp_ncalls++;
    sr2hp_rec *r = native_rec(module, va);
    if (r) {
        r->calls++;
        if (d < SR2HP_DEPTH)
            c->stack[d] = r;
        c->depth = d + 1;
    }
    return d;
}

void sr2hp_native_pop(uint32_t depth)
{
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    if (c)
        c->depth = depth;
}

sr2hp_ctx *sr2hp_new_ctx(void)
{
    sr2hp_ctx *c = (sr2hp_ctx *)calloc(1, sizeof *c);
    if (!c)
        abort();
    if (nctx < MAX_THREADS)
        c->no = nctx, ctxs[nctx++] = c;
    g_recomp_probe_ctx = c;
    return c;
}

/* Draws by function (study: which of the game's code draws the course, 2026-11-13): at each
 * d3d_draw, every lifted function on the game thread's shadow stack (each once) gets the draw,
 * its vertices, and whether it was drawn from the frozen scenery or made by a native gen path.
 * The game's thread only; written by sr2hp_dump, sorted by draws. */
#define DN_MAX 65536
static struct { uint32_t draws, frozen, gen, verts, fverts, mark; } dn[DN_MAX];
static sr2hp_rec *dn_rec[DN_MAX];
static uint32_t dn_mark, dn_total, dn_ftotal, dn_gtotal;
/* The same by slices of frames (2026-11-19: what the heavy views draw more of): every
 * SR2HP_DRAW_BUCKET bench frames (100 by default; 0 off), each function with at least one draw
 * in four frames of the slice: « [hdb] B first last frames us draws frozen gen » then « [hdb] mod
 * va draws frozen verts », to sr2.log (written by its own thread). Counts only, no clock read:
 * the slice's us is the bench's own frame time (the probe's cost in it). Read by
 * study/tools/hot_draws.py against bench.csv's frames. */
#define BK_IDS 4096
static struct { uint32_t draws, frozen, verts; } bk[DN_MAX];
static uint32_t bk_ids[BK_IDS], bk_n, bk_first = UINT32_MAX, bk_frames, bk_draws, bk_frozen, bk_gen;
static uint64_t bk_us;
void sr2hp_draw_frame(uint32_t step, uint32_t us)
{
    static int size = -1;
    if (size < 0) {
        const char *e = getenv("SR2HP_DRAW_BUCKET");
        size = e && *e ? atoi(e) : 100;
        if (size < 0)
            size = 0;
        if (size)
            fprintf(stderr, "[hdb] draws by function every %d frames\n", size);
    }
    if (!size)
        return;
    if (bk_first == UINT32_MAX)
        bk_first = step;
    bk_frames++, bk_us += us;
    if (bk_frames < (uint32_t)size)
        return;
    fprintf(stderr, "[hdb] B %u %u frames %u us %llu draws %u frozen %u gen %u\n", bk_first, step, bk_frames,
            (unsigned long long)bk_us, bk_draws, bk_frozen, bk_gen);
    for (uint32_t k = 0; k < bk_n; k++) {
        const uint32_t i = bk_ids[k];
        if (bk[i].draws * 4u >= bk_frames)
            fprintf(stderr, "[hdb] %s 0x%08x %u %u %u\n", dn_rec[i]->mod, dn_rec[i]->va, bk[i].draws, bk[i].frozen, bk[i].verts);
        bk[i].draws = bk[i].frozen = bk[i].verts = 0;
    }
    bk_n = 0, bk_first = UINT32_MAX, bk_frames = 0, bk_us = 0, bk_draws = bk_frozen = bk_gen = 0;
}

void sr2hp_draw_note(int kind, uint32_t nv)    /* kind 0 copied, 1 frozen, 2 gen */
{
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    if (!c)
        return;
    const uint32_t d = c->depth < SR2HP_DEPTH ? c->depth : SR2HP_DEPTH;
    ++dn_mark;
    dn_total++, dn_ftotal += kind == 1, dn_gtotal += kind == 2;
    bk_draws++, bk_frozen += kind == 1, bk_gen += kind == 2;
    for (uint32_t i = 0; i < d; i++) {
        sr2hp_rec *r = c->stack[i];
        if (!r || r->id >= DN_MAX || dn[r->id].mark == dn_mark)
            continue;
        dn[r->id].mark = dn_mark, dn_rec[r->id] = r;
        dn[r->id].draws++, dn[r->id].verts += nv;
        if (!bk[r->id].draws++ && bk_n < BK_IDS)
            bk_ids[bk_n++] = r->id;
        bk[r->id].frozen += kind == 1, bk[r->id].verts += nv;
        if (kind == 1)
            dn[r->id].frozen++, dn[r->id].fverts += nv;
        dn[r->id].gen += kind == 2;
    }
}

/* The « other » draws by call chain (2026-12-03, TODO item 1a: race 4's draws outside the scene's
 * pass): a HOTPROBE=1 SCENETAG=1 build with cullstat=1. At each 3D draw outside the scene's pass
 * (src/hle/exe/scene.c's tag 0 or 15), the HO_DEPTH innermost functions of the game thread's shadow
 * stack are its key; counted with whether the draw is wholly outside the view (cullstat.c), within
 * the steps SR2HP_OTHER=from:to (default race 4 of champ10_1, 16495:23211), over all those frames
 * and over the heavy ones (SR2HP_OTHER_HEAVY 3D draws or more, default 300). « [hother] » lines at
 * sr2hp_dump. Counts only: picture and state untouched. */
#define HO_DEPTH 6
#define HO_BITS 12
#define HO_FRAME 4096
typedef struct { sr2hp_rec *k[HO_DEPTH]; uint32_t n, out, hn, hout, used; } ho_ent;
static ho_ent ho[1u << HO_BITS];
static uint32_t ho_fr[HO_FRAME][2], ho_nfr, ho_draws, ho_full, ho_from = 16495, ho_to = 23211, ho_heavy = 300;
static uint32_t ho_frames, ho_hframes, ho_all3d, ho_hall3d;
static int ho_asked;
static void ho_ask(void)
{
    ho_asked = 1;
    const char *e = getenv("SR2HP_OTHER");
    if (e && *e)
        sscanf(e, "%u:%u", &ho_from, &ho_to);
    e = getenv("SR2HP_OTHER_HEAVY");
    if (e && *e)
        ho_heavy = (uint32_t)atoi(e);
    fprintf(stderr, "[hother] the other draws by call chain, steps %u to %u, heavy at %u draws\n", ho_from, ho_to, ho_heavy);
}

void sr2hp_other_note(int other, int out)     /* each 3D draw cullstat saw; other: outside the scene's pass */
{
    if (!ho_asked)
        ho_ask();
    ho_draws++;
    if (!other)
        return;
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    if (!c || ho_nfr >= HO_FRAME)
        return;
    sr2hp_rec *k[HO_DEPTH] = {0};
    const uint32_t d = c->depth < SR2HP_DEPTH ? c->depth : SR2HP_DEPTH;
    for (uint32_t i = 0; i < HO_DEPTH && i < d; i++)
        k[i] = c->stack[d - 1 - i];
    uint32_t h = 2166136261u;
    for (int i = 0; i < HO_DEPTH; i++)
        h = (h ^ (uint32_t)((uintptr_t)k[i] >> 3)) * 16777619u;
    const uint32_t mask = (1u << HO_BITS) - 1;
    for (uint32_t p = 0, j = h & mask; p <= mask; p++, j = (j + 1) & mask) {
        if (ho[j].used && !memcmp(ho[j].k, k, sizeof k)) {
            ho_fr[ho_nfr][0] = j, ho_fr[ho_nfr++][1] = (uint32_t)out;
            return;
        }
        if (!ho[j].used) {
            ho[j].used = 1, memcpy(ho[j].k, k, sizeof k);
            ho_fr[ho_nfr][0] = j, ho_fr[ho_nfr++][1] = (uint32_t)out;
            return;
        }
    }
    ho_full++;
}

void sr2hp_other_frame(uint32_t step)         /* each present */
{
    if (step >= ho_from && step <= ho_to && ho_draws) {
        const int heavy = ho_draws >= ho_heavy;
        ho_frames++, ho_all3d += ho_draws;
        if (heavy)
            ho_hframes++, ho_hall3d += ho_draws;
        for (uint32_t i = 0; i < ho_nfr; i++) {
            ho_ent *e = &ho[ho_fr[i][0]];
            e->n++, e->out += ho_fr[i][1];
            if (heavy)
                e->hn++, e->hout += ho_fr[i][1];
        }
    }
    ho_nfr = 0, ho_draws = 0;
}

static int ho_cmp(const void *a, const void *b)
{
    const ho_ent *x = &ho[*(const uint32_t *)a], *y = &ho[*(const uint32_t *)b];
    return x->hn != y->hn ? (x->hn < y->hn ? 1 : -1) : x->n < y->n ? 1 : x->n > y->n ? -1 : 0;
}

static void ho_dump(void)
{
    static uint32_t order[1u << HO_BITS];
    uint32_t n = 0;
    for (uint32_t i = 0; i < (1u << HO_BITS); i++)
        if (ho[i].used && ho[i].n)
            order[n++] = i;
    if (!ho_frames)
        return;
    qsort(order, n, sizeof order[0], ho_cmp);
    fprintf(stderr, "[hother] frames %u (3D draws %u), heavy %u (3D draws %u), chains %u, lost %u\n", ho_frames, ho_all3d,
            ho_hframes, ho_hall3d, n, ho_full);
    for (uint32_t m = 0; m < n && m < 200; m++) {
        const ho_ent *e = &ho[order[m]];
        fprintf(stderr, "[hother] all %u out %u heavy %u out %u |", e->n, e->out, e->hn, e->hout);
        for (int i = 0; i < HO_DEPTH && e->k[i]; i++)
            fprintf(stderr, " %s:0x%08x", e->k[i]->mod, e->k[i]->va);
        fputc('\n', stderr);
    }
}

static int dn_cmp(const void *a, const void *b)
{
    const uint32_t x = dn[*(const uint32_t *)a].draws, y = dn[*(const uint32_t *)b].draws;
    return x < y ? 1 : x > y ? -1 : 0;
}

#ifdef SR2HP_EDGES
/* the calls by caller and callee (hotprobe.h SR2HP_EDGES): an open table, its keys set once by a
 * compare-and-swap (several guest threads), the counts plain (a study count) */
#define ED_BITS 20
static struct { sr2hp_rec *volatile p, *volatile c; uint32_t n; } ed[1u << ED_BITS];
static uint32_t ed_full;
void sr2hp_edge(sr2hp_rec *parent, sr2hp_rec *child)
{
    if (!parent)
        return;
    uint32_t k = (uint32_t)(((uintptr_t)parent >> 4) * 2654435761u ^ ((uintptr_t)child >> 4) * 40503u) & ((1u << ED_BITS) - 1);
    for (uint32_t probe = 0; probe < 64; probe++, k = (k + 1) & ((1u << ED_BITS) - 1)) {
        if (ed[k].c == child && ed[k].p == parent) {
            ed[k].n++;
            return;
        }
        if (!ed[k].c && __sync_bool_compare_and_swap(&ed[k].c, NULL, child)) {
            ed[k].p = parent, ed[k].n = 1;
            return;
        }
    }
    ed_full++;
}

static void ed_dump(void)
{
    const char *n = getenv("SR2HP_EDGES_OUT");
    FILE *f = fopen(n && *n ? n : "hotprobe_edges.txt", "w");
    if (!f)
        return;
    fprintf(f, "# caller_module caller_va callee_module callee_va calls; lost %u\n", ed_full);
    for (uint32_t k = 0; k < (1u << ED_BITS); k++)
        if (ed[k].c && ed[k].p)
            fprintf(f, "E %s 0x%08x %s 0x%08x %u\n", ed[k].p->mod, ed[k].p->va, ed[k].c->mod, ed[k].c->va, ed[k].n);
    fclose(f);
}
#endif

void sr2hp_dump(void)
{
    static uint32_t order[DN_MAX];
#ifdef SR2HP_EDGES
    ed_dump();
#endif
    ho_dump();
    uint32_t n = 0;
    if (!dn_total)
        return;
    for (uint32_t i = 0; i < DN_MAX; i++)
        if (dn[i].draws)
            order[n++] = i;
    qsort(order, n, sizeof order[0], dn_cmp);
    fprintf(stderr, "[hotdraw] %u draws, %u from the frozen scenery, %u native gen\n", dn_total, dn_ftotal, dn_gtotal);
    for (uint32_t k = 0; k < n && k < 400; k++) {
        const uint32_t i = order[k];
        fprintf(stderr, "[hotdraw] %s 0x%08x draws %u frozen %u gen %u verts %u fverts %u calls %u\n", dn_rec[i]->mod, dn_rec[i]->va,
                dn[i].draws, dn[i].frozen, dn[i].gen, dn[i].verts, dn[i].fverts, dn_rec[i]->calls);
    }
    fflush(stderr);
}
#else
/* ---- SR2FX: the effects ---- */
#include <stddef.h>
#include <sys/mman.h>
#include "recomp_types.h"                  /* the guest's registers, g_fs_base, g_mem_base */
const char *hle_name(uint32_t va);      /* host_lite.c */

/* set by RECOMP_CALL_SITE (RECOMP_TRACK_CALL_SITES); g_jump_slot unused here */
uint32_t g_call_site, g_jump_slot;

#define RNG_VA 0x4cdc20u                /* rules.md: the one generator */
#define GRANULES (1ull << 30)           /* 4 bytes of the guest each */

/* one word per granule; only the pages touched exist */
static uint64_t *s_written, *s_read, *s_live;
static uint32_t *s_writer;
static void *shadow(size_t size)
{
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) {
        perror("[fx] shadow memory");
        abort();
    }
    return p;
}

enum { CLS_GFX, CLS_SND, CLS_INPUT, CLS_FILE, CLS_TIME, CLS_SYNC, CLS_OTHER, CLS_COUNT };
static const char *const CLS_NAME[CLS_COUNT] = { "gfx", "snd", "input", "file", "time", "sync", "other" };

static int classify(const char *n)
{
    static const char *const gfx[] = { "dev::", "surf::", "vp::", "light::", "mat::", "tex::", "clip::", "d3d::", "dd::", "Device3", "DirectDraw", "Surface4", "Viewport", "Direct3D", "Texture", "Material", "Palette", NULL };
    static const char *const snd[] = { "DirectSound", "waveOut", "Sound", "mci", "aux", "midi", NULL };
    static const char *const in[] = { "DirectInput", "XInput", "Joy", "joy", "GetAsyncKeyState", "GetKey", "Input", NULL };
    static const char *const fil[] = { "File", "Directory", "Find", "_lopen", "_lread", "_hread", NULL };
    static const char *const tim[] = { "timeGet", "timeSet", "timeKill", "timeBegin", "timeEnd", "QueryPerformance", "GetTickCount", "GetSystemTime", "GetLocalTime", NULL };
    static const char *const syn[] = { "Sleep", "Interlocked", "WaitFor", "CriticalSection", "Event", "Thread", "Mutex", "Semaphore", NULL };
    const char *const *const groups[] = { gfx, snd, in, fil, tim, syn };
    for (int k = 0; k < 6; k++)
        for (const char *const *g = groups[k]; *g; g++)
            if (strstr(n, *g))
                return k;
    return CLS_OTHER;
}

/* ---- tables ---- */
typedef struct { uint32_t a, b, c, n; } row;     /* a key of three words and a count */
typedef struct { row *t; uint32_t size, used, lost; } table;

static row *table_at(table *tb, uint32_t a, uint32_t b, uint32_t c)
{
    if (!tb->t) {
        tb->size = 1u << 20;
        tb->t = (row *)calloc(tb->size, sizeof(row));
        if (!tb->t)
            abort();
    }
    uint32_t h = ((a * 2654435761u) ^ (b * 40503u) ^ (c * 2246822519u)) & (tb->size - 1);
    for (uint32_t p = 0; p < 256; p++, h = (h + 1) & (tb->size - 1)) {
        row *r = &tb->t[h];
        if (r->n && r->a == a && r->b == b && r->c == c)
            return r;
        if (!r->n) {
            r->a = a, r->b = b, r->c = c;
            tb->used++;
            return r;
        }
    }
    tb->lost++;
    return NULL;
}

static table edges, imports;            /* (caller, callee, site), (function, import, -) */
static table escapes;                   /* (root, writer, reader) */
static table esc_addr;                  /* (writer, reader, 16-byte block): where the escapes are */

typedef struct {
    sr2hp_rec *rec;
    uint64_t acts, escapes, stack_out, rng, read_words, live_words, written_words, reads_out;
} root_t;
static root_t roots[SR2FX_MAX_ROOTS];
static int nroots;

static struct { char mod[32]; uint32_t va; int bit; } root_cfg[SR2FX_MAX_ROOTS];
static int nroot_cfg, cfg_done;
#define MAX_DROPS 32
static struct { char mod[32]; uint32_t va, pop, eax; int set_eax; } drops[MAX_DROPS];
static int ndrops;

/* SR2FX_ROOTS: a file of "<module> <va>" lines. SR2FX_DROP: comma-separated
 * "<module>:<va>:<bytes popped>:<eax or ->". */
static void load_cfg(void)
{
    cfg_done = 1;
    const char *rf = getenv("SR2FX_ROOTS"), *d = getenv("SR2FX_DROP");
    s_written = (uint64_t *)shadow(GRANULES * 8);
    s_read = (uint64_t *)shadow(GRANULES * 8);
    s_live = (uint64_t *)shadow(GRANULES * 8);
    s_writer = (uint32_t *)shadow(GRANULES * 4);
    if (rf && *rf) {
        FILE *f = fopen(rf, "r");
        char line[128];
        if (!f) {
            fprintf(stderr, "[fx] cannot read SR2FX_ROOTS %s\n", rf);
            exit(3);
        }
        while (fgets(line, sizeof line, f) && nroot_cfg < SR2FX_MAX_ROOTS)
            if (line[0] != '#' && sscanf(line, "%31s %x", root_cfg[nroot_cfg].mod, &root_cfg[nroot_cfg].va) == 2)
                root_cfg[nroot_cfg].bit = nroot_cfg, nroot_cfg++;
        fclose(f);
        nroots = nroot_cfg;
    }
    while (d && *d && ndrops < MAX_DROPS) {
        char eax[16] = "";
        if (sscanf(d, "%31[^:]:%x:%x:%15[^,]", drops[ndrops].mod, &drops[ndrops].va, &drops[ndrops].pop, eax) != 4) {
            fprintf(stderr, "[fx] SR2FX_DROP: cannot read \"%s\"\n", d);
            exit(3);
        }
        drops[ndrops].set_eax = eax[0] != '-';
        if (drops[ndrops].set_eax)
            drops[ndrops].eax = (uint32_t)strtoul(eax, NULL, 16);
        ndrops++;
        d = strchr(d, ',');
        d = d ? d + 1 : NULL;
    }
}

void sr2hp_register(sr2hp_rec *r)
{
    if (!cfg_done)
        load_cfg();
    r->id = ++nrecs;
    r->root = -1;
    for (int i = 0; i < nroot_cfg; i++)
        if (root_cfg[i].va == r->va && !strcmp(root_cfg[i].mod, r->mod)) {
            r->root = root_cfg[i].bit;
            roots[r->root].rec = r;
        }
    for (int i = 0; i < ndrops; i++)
        if (drops[i].va == r->va && !strcmp(drops[i].mod, r->mod)) {
            r->drop = 1;
            r->drop_pop = drops[i].pop;
            r->drop_set_eax = (uint8_t)drops[i].set_eax;
            r->drop_eax = drops[i].eax;
            fprintf(stderr, "[fx] dropping %s 0x%08x\n", r->mod, r->va);
        }
    r->next = recs;
    recs = r;
}

sr2hp_ctx *sr2hp_new_ctx(void)
{
    sr2hp_ctx *c = (sr2hp_ctx *)calloc(1, sizeof *c);
    if (!c)
        abort();
    if (nctx < MAX_THREADS)
        c->no = nctx, ctxs[nctx++] = c;
    /* the simulated TIB: fs:[4] StackBase, fs:[8] StackLimit */
    uint32_t hi = *(uint32_t *)((uintptr_t)g_fs_base + g_mem_base + 4), lo = *(uint32_t *)((uintptr_t)g_fs_base + g_mem_base + 8);
    c->stack_lo = lo, c->stack_size = hi - lo;
    g_recomp_probe_ctx = c;
    return c;
}

void sr2fx_enter(sr2hp_frame *f, sr2hp_rec *r)
{
    sr2hp_ctx *c = f->c;
    f->r = r;
    f->mask = c->mask;
    f->esp = g_esp, f->ebx = g_ebx, f->esi = g_esi, f->edi = g_edi, f->ebp = g_ebp;
    f->fp_top = g_fp_top;
    r->threads |= 1u << (c->no & 31);
    /* the call: from the frame below, at the address the call site recorded */
    if (f->depth && f->depth <= SR2HP_DEPTH && c->stack[f->depth - 1]) {
        row *e = table_at(&edges, c->stack[f->depth - 1]->id, r->id, g_call_site);
        if (e)
            e->n++;
    }
    g_call_site = 0;                    /* a tail jump or a host's call has none */
    if (r->root >= 0) {
        uint64_t bit = 1ull << r->root;
        if (!(c->mask & bit)) {
            c->mask |= bit;
            c->root_esp[r->root] = g_esp;
            roots[r->root].acts++;
        }
    }
}

void sr2fx_leave(sr2hp_frame *f)
{
    sr2hp_ctx *c = f->c;
    sr2hp_rec *r = f->r;
    c->depth = f->depth;
    c->mask = f->mask;
    int32_t pop = (int32_t)(g_esp - f->esp) - 4, fp = g_fp_top - f->fp_top;
    if (!r->ret_n) {
        r->eax0 = g_eax, r->pop0 = pop, r->fp0 = fp;
    } else {
        r->ret_var |= g_eax != r->eax0;
        r->pop_var |= pop != r->pop0;
        r->fp_var |= fp != r->fp0;
    }
    r->ret_n++;
    if (r->eax_nseen < 6) {
        int k = 0;
        while (k < r->eax_nseen && r->eax_seen[k] != g_eax)
            k++;
        if (k == r->eax_nseen)
            r->eax_seen[r->eax_nseen++] = g_eax;
    }
    r->clobbers |= (g_ebx != f->ebx) | (g_esi != f->esi) << 1 | (g_edi != f->edi) << 2 | (g_ebp != f->ebp) << 3;
}

void sr2fx_icall(uint32_t va)
{
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    static uint8_t cls[0x10000 / 16];   /* the whole range RECOMP_ICALL_PROBE lets through */
    static uint8_t known[0x10000 / 16];
    if (!c || !c->depth)
        return;
    uint32_t i = (va - 0x7F000000u) / 16;
    if (i >= sizeof cls)
        return;
    if (!known[i]) {
        const char *n = hle_name(va);
        known[i] = 1, cls[i] = (uint8_t)classify(n ? n : "");
    }
    uint32_t d = c->depth > SR2HP_DEPTH ? SR2HP_DEPTH : c->depth;
    if (c->stack[d - 1]) {
        row *e = table_at(&imports, c->stack[d - 1]->id, va, 0);
        if (e)
            e->n++;
    }
    for (uint32_t k = 0; k < d; k++)
        if (c->stack[k])
            c->stack[k]->cls[cls[i]]++;
}

static inline sr2hp_rec *top(sr2hp_ctx *c)
{
    uint32_t d = c->depth;
    return d && d <= SR2HP_DEPTH ? c->stack[d - 1] : NULL;
}

#define EACH_BIT(m, b) for (uint64_t _m = (m); _m && ((b) = __builtin_ctzll(_m), 1); _m &= _m - 1)

static void note(uint32_t va, uint32_t n, int write)
{
    sr2hp_ctx *c = (sr2hp_ctx *)g_recomp_probe_ctx;
    if (!c || !n || !s_written)
        return;
    sr2hp_rec *r = top(c);
    uint64_t mask = c->mask;
    int b;
    if (va - c->stack_lo < c->stack_size) {   /* its own thread's stack */
        if (write) {
            if (r)
                r->stack_writes++;
            EACH_BIT(mask, b)
                if (va >= c->root_esp[b])       /* a frame below the root: the caller's */
                    roots[b].stack_out++;
        }
        return;
    }
    if (r) {
        if (write)
            r->writes++;
        else
            r->reads++;
        if (va <= RNG_VA + 3 && RNG_VA < va + n) {
            if (write)
                r->rng_w++;
            else
                r->rng_r++;
            EACH_BIT(mask, b)
                roots[b].rng++;
        }
    }
    uint32_t id = r ? r->id : 0;
    for (uint64_t g = va >> 2, end = ((uint64_t)va + n - 1) >> 2; g <= end; g++) {
        if (write) {
            uint64_t live = s_read[g] & ~mask & ~s_live[g];
            if (live) {
                s_live[g] |= live;
                EACH_BIT(live, b)
                    roots[b].live_words++;
            }
            uint64_t fresh = mask & ~s_written[g];
            EACH_BIT(fresh, b)
                roots[b].written_words++;
            s_written[g] = mask;
            s_writer[g] = id;
        } else {
            uint64_t w = s_written[g], esc = w & ~mask;
            EACH_BIT(esc, b) {
                roots[b].escapes++;
                row *ea = table_at(&esc_addr, s_writer[g], id, (uint32_t)(g >> 2));
                if (ea)
                    ea->n++;
                row *e = table_at(&escapes, (uint32_t)b, s_writer[g], id);
                if (e)
                    e->n++;
            }
            uint64_t in = mask & ~w & ~s_read[g];
            if (in) {
                s_read[g] |= in;
                EACH_BIT(in, b)
                    roots[b].read_words++;
            }
        }
    }
}

uint32_t sr2fx_nr(uint32_t va, uint32_t n)
{
    note(va, n, 0);
    return va;
}

uint32_t sr2fx_nw(uint32_t va, uint32_t n)
{
    note(va, n, 1);
    return va;
}

uint32_t sr2fx_nrw(uint32_t va, uint32_t n)
{
    note(va, n, 0);
    note(va, n, 1);
    return va;
}

void sr2fx_copy(uint32_t dst, uint32_t src, uint32_t n, uint32_t esz, int df)
{
    uint32_t b = n * esz;
    note(df > 0 ? src : src - b + esz, b, 0);
    note(df > 0 ? dst : dst - b + esz, b, 1);
}

void sr2hp_dump(void)
{
    const char *name = getenv("SR2FX_OUT");
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", name && *name ? name : "hotprobe_fx.txt");
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    fprintf(f, "# hotprobe_fx 1: lost rows edges %u imports %u escapes %u addresses %u\n", edges.lost, imports.lost, escapes.lost, esc_addr.lost);
    /* F id module va calls reads writes stack_writes rng_r rng_w threads ret_n eax0 ret_var pop0 pop_var fp0 fp_var clobbers cls... seen... */
    for (sr2hp_rec *r = recs; r; r = r->next) {
        fprintf(f, "F %u %s 0x%08x %u %llu %llu %llu %u %u %u %u 0x%x %u %d %u %d %u %u", r->id, r->mod, r->va, r->calls, (unsigned long long)r->reads,
                (unsigned long long)r->writes, (unsigned long long)r->stack_writes, r->rng_r, r->rng_w, r->threads, r->ret_n, r->eax0, r->ret_var, r->pop0, r->pop_var,
                r->fp0, r->fp_var, r->clobbers);
        for (int k = 0; k < CLS_COUNT; k++)
            fprintf(f, " %s=%u", CLS_NAME[k], r->cls[k]);
        fprintf(f, "\n");
    }
    for (uint32_t i = 0; i < edges.size; i++)
        if (edges.t[i].n)
            fprintf(f, "E %u %u 0x%08x %u\n", edges.t[i].a, edges.t[i].b, edges.t[i].c, edges.t[i].n);
    for (uint32_t i = 0; i < imports.size; i++)
        if (imports.t[i].n) {
            const char *n = hle_name(imports.t[i].b);
            fprintf(f, "I %u %u %s\n", imports.t[i].a, imports.t[i].n, n ? n : "?");
        }
    /* R bit id module va activations escapes stack_out rng read_words live_words written_words */
    for (int i = 0; i < nroots; i++)
        if (roots[i].rec)
            fprintf(f, "R %d %u %s 0x%08x %llu %llu %llu %llu %llu %llu %llu\n", i, roots[i].rec->id, roots[i].rec->mod, roots[i].rec->va, (unsigned long long)roots[i].acts,
                    (unsigned long long)roots[i].escapes, (unsigned long long)roots[i].stack_out, (unsigned long long)roots[i].rng, (unsigned long long)roots[i].read_words,
                    (unsigned long long)roots[i].live_words, (unsigned long long)roots[i].written_words);
    for (uint32_t i = 0; i < escapes.size; i++)
        if (escapes.t[i].n)
            fprintf(f, "X %u %u %u %u\n", escapes.t[i].a, escapes.t[i].b, escapes.t[i].c, escapes.t[i].n);
    /* A writer reader block n: the guest address block * 16 (bytes [block * 16, + 16)) */
    for (uint32_t i = 0; i < esc_addr.size; i++)
        if (esc_addr.t[i].n)
            fprintf(f, "A %u %u %u %u\n", esc_addr.t[i].a, esc_addr.t[i].b, esc_addr.t[i].c, esc_addr.t[i].n);
    fclose(f);
    rename(tmp, name && *name ? name : "hotprobe_fx.txt");
}
uint32_t sr2hp_native_push(const char *module, uint32_t va) { (void)module, (void)va; return 0; }
void sr2hp_native_pop(uint32_t depth) { (void)depth; }
void sr2hp_draw_frame(uint32_t step, uint32_t us) { (void)step, (void)us; }
#endif
#endif
